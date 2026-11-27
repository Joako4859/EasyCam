#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <thread>
#include <vector>

#include "check.h"
#include "common/framebus.h"

using namespace wcu;
namespace fs = std::filesystem;

namespace {

fs::path TempFile(const char* name) {
    fs::path dir = fs::temp_directory_path() /
                   ("wcu_framebus_" + std::to_string(GetCurrentProcessId()));
    fs::create_directories(dir);
    fs::path file = dir / name;
    fs::remove(file);
    return file;
}

struct Source {
    uint32_t width, height, stride;
    std::vector<uint8_t> y, uv;
    Source(uint32_t w, uint32_t h, uint8_t yValue, uint8_t uvValue, uint32_t s = 0)
        : width(w), height(h), stride(s ? s : w),
          y(size_t(stride) * h, yValue), uv(size_t(stride) * h / 2, uvValue) {}
    Nv12View View() const { return {y.data(), uv.data(), width, height, stride}; }
};

bool AllEqual(const uint8_t* begin, size_t count, uint8_t value) {
    return std::all_of(begin, begin + count, [value](uint8_t b) { return b == value; });
}

void missing_file() {
    CHECK(!FrameBusReader::Open(TempFile("missing.bin").wstring()));
}

void roundtrip() {
    auto path = TempFile("roundtrip.bin").wstring();
    auto writer = FrameBusWriter::Create(path, {1920, 1080, 30});
    CHECK(writer.has_value());
    auto reader = FrameBusReader::Open(path);
    CHECK(reader.has_value());
    if (!writer || !reader) return;

    BusLimits limits = reader->Limits();
    CHECK(limits.maxWidth == 1920 && limits.maxHeight == 1080 && limits.maxFps == 30);

    Source src(640, 480, 100, 50);
    CHECK(writer->Write(src.View(), 1000));
    Nv12Frame out;
    CHECK(reader->ReadLatest(out, 1500));
    CHECK(out.width == 640 && out.height == 480);
    CHECK(out.data.size() == 640 * 480 * 3 / 2);
    if (out.data.size() != 640 * 480 * 3 / 2) return;
    CHECK(AllEqual(out.data.data(), 640 * 480, 100));
    CHECK(AllEqual(out.data.data() + 640 * 480, 640 * 480 / 2, 50));

    Nv12View view = out.View();
    CHECK(view.stride == 640 && view.y == out.data.data() && view.uv == out.data.data() + 640 * 480);
}

void latest_frame_wins() {
    auto path = TempFile("latest.bin").wstring();
    auto writer = FrameBusWriter::Create(path, {1920, 1080, 30});
    auto reader = FrameBusReader::Open(path);
    CHECK(writer && reader);
    if (!writer || !reader) return;
    for (uint8_t value = 1; value <= 7; ++value) {
        Source src(64, 48, value, 128);
        CHECK(writer->Write(src.View(), 1000));
        Nv12Frame out;
        CHECK(reader->ReadLatest(out, 1000));
        CHECK(!out.data.empty() && out.data[0] == value);
    }
}

void padded_stride() {
    auto path = TempFile("stride.bin").wstring();
    auto writer = FrameBusWriter::Create(path, {1920, 1080, 30});
    auto reader = FrameBusReader::Open(path);
    CHECK(writer && reader);
    if (!writer || !reader) return;
    Source src(64, 48, 0, 0, 80);
    for (uint32_t row = 0; row < 48; ++row) {
        std::fill_n(src.y.begin() + row * 80, 64, uint8_t(row));
        std::fill_n(src.y.begin() + row * 80 + 64, 16, uint8_t(255));
    }
    for (uint32_t row = 0; row < 24; ++row) {
        std::fill_n(src.uv.begin() + row * 80, 64, uint8_t(100 + row));
        std::fill_n(src.uv.begin() + row * 80 + 64, 16, uint8_t(255));
    }
    CHECK(writer->Write(src.View(), 1000));
    Nv12Frame out;
    CHECK(reader->ReadLatest(out, 1000));
    CHECK(out.data.size() == 64 * 48 * 3 / 2);
    if (out.data.size() != 64 * 48 * 3 / 2) return;
    CHECK(AllEqual(out.data.data() + 47 * 64, 64, 47));
    CHECK(AllEqual(out.data.data() + 64 * 48 + 23 * 64, 64, 123));
}

void stale() {
    auto path = TempFile("stale.bin").wstring();
    auto writer = FrameBusWriter::Create(path, {1920, 1080, 30});
    auto reader = FrameBusReader::Open(path);
    CHECK(writer && reader);
    if (!writer || !reader) return;
    Source src(640, 480, 100, 50);
    CHECK(writer->Write(src.View(), 1000));
    Nv12Frame out;
    CHECK(reader->ReadLatest(out, 2000));
    CHECK(!reader->ReadLatest(out, 2001));
}

void no_frame_yet() {
    auto path = TempFile("empty.bin").wstring();
    auto writer = FrameBusWriter::Create(path, {1920, 1080, 30});
    auto reader = FrameBusReader::Open(path);
    CHECK(writer && reader);
    if (!writer || !reader) return;
    Nv12Frame out;
    CHECK(!reader->ReadLatest(out, 0));
}

void oversize() {
    auto path = TempFile("oversize.bin").wstring();
    auto writer = FrameBusWriter::Create(path, {3840, 2160, 30});
    CHECK(writer.has_value());
    if (!writer) return;
    Source big(4096, 2160, 1, 1);
    CHECK(!writer->Write(big.View(), 1000));
    Source uhd(3840, 2160, 1, 1);
    CHECK(writer->Write(uhd.View(), 1000));
    Source portrait(2160, 3840, 1, 1);
    CHECK(writer->Write(portrait.View(), 1000));
    Source odd(641, 480, 1, 1);
    CHECK(!writer->Write(odd.View(), 1000));
    Nv12View empty{nullptr, nullptr, 0, 0, 0};
    CHECK(!writer->Write(empty, 1000));
}

void bad_header() {
    auto zeros = TempFile("zeros.bin");
    {
        std::ofstream f(zeros, std::ios::binary);
        std::vector<char> data(100, 0);
        f.write(data.data(), data.size());
    }
    CHECK(!FrameBusReader::Open(zeros.wstring()));

    auto full = TempFile("fullzeros.bin");
    { std::ofstream f(full, std::ios::binary); }
    fs::resize_file(full, 40u * 1024 * 1024);
    CHECK(!FrameBusReader::Open(full.wstring()));

    auto truncated = TempFile("truncated.bin");
    { CHECK(FrameBusWriter::Create(truncated.wstring(), {1920, 1080, 30}).has_value()); }
    CHECK(FrameBusReader::Open(truncated.wstring()).has_value());
    fs::resize_file(truncated, 8192);
    CHECK(!FrameBusReader::Open(truncated.wstring()));
}

// El programa se reinicia mientras la camara virtual sigue con el archivo abierto.
void writer_restart() {
    auto path = TempFile("restart.bin").wstring();
    auto first = FrameBusWriter::Create(path, {1920, 1080, 30});
    auto reader = FrameBusReader::Open(path);
    CHECK(first && reader);
    if (!first || !reader) return;
    Source a(64, 48, 1, 1);
    CHECK(first->Write(a.View(), 1000));
    first.reset();

    auto second = FrameBusWriter::Create(path, {3840, 2160, 60});
    CHECK(second.has_value());
    if (!second) return;
    Nv12Frame out;
    CHECK(!reader->ReadLatest(out, 1000));
    CHECK(reader->Limits().maxWidth == 3840 && reader->Limits().maxFps == 60);
    Source b(64, 48, 2, 2);
    CHECK(second->Write(b.View(), 1000));
    CHECK(reader->ReadLatest(out, 1000));
    CHECK(!out.data.empty() && out.data[0] == 2);
}

void no_tearing() {
    auto path = TempFile("tearing.bin").wstring();
    auto writer = FrameBusWriter::Create(path, {1920, 1080, 30});
    auto reader = FrameBusReader::Open(path);
    CHECK(writer && reader);
    if (!writer || !reader) return;

    std::atomic<bool> done{false};
    std::thread producer([&] {
        Source src(640, 480, 0, 0);
        for (int i = 0; i < 2000; ++i) {
            uint8_t value = uint8_t(i % 251);
            std::fill(src.y.begin(), src.y.end(), value);
            std::fill(src.uv.begin(), src.uv.end(), value);
            writer->Write(src.View(), 1000);
        }
        done = true;
    });

    int good = 0, torn = 0;
    Nv12Frame out;
    while (!done || good == 0) {
        if (reader->ReadLatest(out, 1000)) {
            ++good;
            if (!AllEqual(out.data.data(), out.data.size(), out.data[0])) ++torn;
        }
    }
    producer.join();
    CHECK(good > 0);
    CHECK(torn == 0);
}

void default_path() {
    fs::path path(DefaultBusPath());
    CHECK(path.filename() == L"frames.bin");
    CHECK(path.parent_path().filename() == L"WebcamUsb");
}

}  // namespace

int main() {
    missing_file();
    roundtrip();
    latest_frame_wins();
    padded_stride();
    stale();
    no_frame_yet();
    oversize();
    bad_header();
    writer_restart();
    no_tearing();
    default_path();
    return check_result();
}
