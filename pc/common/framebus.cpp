#include "common/framebus.h"

#include <windows.h>

#include <shlobj.h>

#include <atomic>
#include <cstring>
#include <filesystem>

namespace wcu {
namespace {

constexpr uint32_t kMagic = 0x42554357;  // "WCUB"
constexpr uint32_t kVersion = 1;
constexpr uint32_t kSlotCount = 3;
constexpr uint32_t kSlotCapacity = 3840 * 2160 * 3 / 2;
constexpr uint32_t kHeaderBytes = 4096;
constexpr uint64_t kFileBytes = kHeaderBytes + uint64_t(kSlotCount) * kSlotCapacity;
constexpr uint32_t kNoSlot = 0xFFFFFFFF;
constexpr int kReadAttempts = 4;

struct SlotHeader {
    std::atomic<uint64_t> sequence;  // impar mientras se escribe
    std::atomic<uint64_t> timestampMs;
    std::atomic<uint32_t> width;
    std::atomic<uint32_t> height;
};

struct BusHeader {
    std::atomic<uint32_t> magic;
    std::atomic<uint32_t> version;
    std::atomic<uint32_t> maxWidth;
    std::atomic<uint32_t> maxHeight;
    std::atomic<uint32_t> maxFps;
    std::atomic<uint32_t> latest;
    SlotHeader slots[kSlotCount];
};

static_assert(sizeof(BusHeader) <= kHeaderBytes);
static_assert(std::atomic<uint64_t>::is_always_lock_free);
static_assert(std::atomic<uint32_t>::is_always_lock_free);

bool ValidSize(uint32_t width, uint32_t height) {
    if (width == 0 || height == 0 || width % 2 != 0 || height % 2 != 0) return false;
    return uint64_t(width) * height * 3 / 2 <= kSlotCapacity;
}

}  // namespace

namespace detail {

struct BusMapping {
    HANDLE file = INVALID_HANDLE_VALUE;
    HANDLE mapping = nullptr;
    uint8_t* base = nullptr;

    ~BusMapping() {
        if (base) UnmapViewOfFile(base);
        if (mapping) CloseHandle(mapping);
        if (file != INVALID_HANDLE_VALUE) CloseHandle(file);
    }

    BusHeader* Header() const { return reinterpret_cast<BusHeader*>(base); }
    uint8_t* Slot(uint32_t index) const {
        return base + kHeaderBytes + size_t(index) * kSlotCapacity;
    }

    static std::unique_ptr<BusMapping> Open(const std::wstring& path, bool writable) {
        auto m = std::make_unique<BusMapping>();
        m->file = CreateFileW(
            path.c_str(), writable ? GENERIC_READ | GENERIC_WRITE : GENERIC_READ,
            FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
            writable ? OPEN_ALWAYS : OPEN_EXISTING, FILE_ATTRIBUTE_TEMPORARY, nullptr);
        if (m->file == INVALID_HANDLE_VALUE) return nullptr;

        if (!writable) {
            LARGE_INTEGER size{};
            if (!GetFileSizeEx(m->file, &size) || uint64_t(size.QuadPart) < kFileBytes)
                return nullptr;
        }
        // Al escribir, CreateFileMapping amplia el archivo hasta el tamano pedido.
        m->mapping = CreateFileMappingW(
            m->file, nullptr, writable ? PAGE_READWRITE : PAGE_READONLY,
            DWORD(kFileBytes >> 32), DWORD(kFileBytes), nullptr);
        if (!m->mapping) return nullptr;
        m->base = static_cast<uint8_t*>(MapViewOfFile(
            m->mapping, writable ? FILE_MAP_WRITE : FILE_MAP_READ, 0, 0, size_t(kFileBytes)));
        if (!m->base) return nullptr;
        return m;
    }
};

}  // namespace detail

FrameBusWriter::FrameBusWriter(std::unique_ptr<detail::BusMapping> mapping)
    : mapping_(std::move(mapping)) {}
FrameBusWriter::FrameBusWriter(FrameBusWriter&&) noexcept = default;
FrameBusWriter& FrameBusWriter::operator=(FrameBusWriter&&) noexcept = default;
FrameBusWriter::~FrameBusWriter() = default;

std::optional<FrameBusWriter> FrameBusWriter::Create(const std::wstring& path, BusLimits limits) {
    std::error_code ignored;
    std::filesystem::create_directories(std::filesystem::path(path).parent_path(), ignored);
    auto mapping = detail::BusMapping::Open(path, true);
    if (!mapping) return std::nullopt;

    BusHeader* header = mapping->Header();
    header->latest.store(kNoSlot);
    // Las secuencias no vuelven a cero: un lector abierto no debe confundir
    // un fotograma nuevo con el que estaba copiando.
    for (SlotHeader& slot : header->slots) {
        uint64_t sequence = slot.sequence.load();
        slot.sequence.store(sequence + (sequence % 2));
        slot.width.store(0);
        slot.height.store(0);
    }
    header->maxWidth.store(limits.maxWidth);
    header->maxHeight.store(limits.maxHeight);
    header->maxFps.store(limits.maxFps);
    header->version.store(kVersion);
    header->magic.store(kMagic);
    return FrameBusWriter(std::move(mapping));
}

bool FrameBusWriter::Write(const Nv12View& frame, uint64_t nowMs) {
    if (!mapping_ || !frame.y || !frame.uv || frame.stride < frame.width ||
        !ValidSize(frame.width, frame.height))
        return false;

    BusHeader* header = mapping_->Header();
    uint32_t latest = header->latest.load(std::memory_order_relaxed);
    uint32_t index = latest < kSlotCount ? (latest + 1) % kSlotCount : 0;
    SlotHeader& slot = header->slots[index];

    uint64_t sequence = slot.sequence.load(std::memory_order_relaxed);
    slot.sequence.store(sequence + 1, std::memory_order_relaxed);
    std::atomic_thread_fence(std::memory_order_release);

    uint8_t* destination = mapping_->Slot(index);
    for (uint32_t row = 0; row < frame.height; ++row, destination += frame.width)
        std::memcpy(destination, frame.y + size_t(row) * frame.stride, frame.width);
    for (uint32_t row = 0; row < frame.height / 2; ++row, destination += frame.width)
        std::memcpy(destination, frame.uv + size_t(row) * frame.stride, frame.width);
    slot.width.store(frame.width, std::memory_order_relaxed);
    slot.height.store(frame.height, std::memory_order_relaxed);
    slot.timestampMs.store(nowMs, std::memory_order_relaxed);

    slot.sequence.store(sequence + 2, std::memory_order_release);
    header->latest.store(index, std::memory_order_release);
    return true;
}

FrameBusReader::FrameBusReader(std::unique_ptr<detail::BusMapping> mapping)
    : mapping_(std::move(mapping)) {}
FrameBusReader::FrameBusReader(FrameBusReader&&) noexcept = default;
FrameBusReader& FrameBusReader::operator=(FrameBusReader&&) noexcept = default;
FrameBusReader::~FrameBusReader() = default;

std::optional<FrameBusReader> FrameBusReader::Open(const std::wstring& path) {
    auto mapping = detail::BusMapping::Open(path, false);
    if (!mapping) return std::nullopt;
    const BusHeader* header = mapping->Header();
    if (header->magic.load() != kMagic || header->version.load() != kVersion)
        return std::nullopt;
    return FrameBusReader(std::move(mapping));
}

BusLimits FrameBusReader::Limits() const {
    const BusHeader* header = mapping_->Header();
    return {header->maxWidth.load(), header->maxHeight.load(), header->maxFps.load()};
}

bool FrameBusReader::ReadLatest(Nv12Frame& out, uint64_t nowMs, uint64_t staleAfterMs) {
    const BusHeader* header = mapping_->Header();
    for (int attempt = 0; attempt < kReadAttempts; ++attempt) {
        uint32_t index = header->latest.load(std::memory_order_acquire);
        if (index >= kSlotCount) return false;
        const SlotHeader& slot = header->slots[index];

        uint64_t before = slot.sequence.load(std::memory_order_acquire);
        if (before % 2 != 0) continue;
        uint32_t width = slot.width.load(std::memory_order_relaxed);
        uint32_t height = slot.height.load(std::memory_order_relaxed);
        uint64_t timestamp = slot.timestampMs.load(std::memory_order_relaxed);
        if (!ValidSize(width, height)) return false;
        if (nowMs > timestamp && nowMs - timestamp > staleAfterMs) return false;

        size_t bytes = size_t(width) * height * 3 / 2;
        out.data.resize(bytes);
        std::memcpy(out.data.data(), mapping_->Slot(index), bytes);
        std::atomic_thread_fence(std::memory_order_acquire);
        if (slot.sequence.load(std::memory_order_relaxed) != before) continue;

        out.width = width;
        out.height = height;
        return true;
    }
    return false;
}

std::wstring DefaultBusPath() {
    PWSTR folder = nullptr;
    std::wstring base = L"C:\\ProgramData";
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_ProgramData, 0, nullptr, &folder)))
        base = folder;
    CoTaskMemFree(folder);
    return base + L"\\WebcamUsb\\frames.bin";
}

}  // namespace wcu
