// Bus de fotogramas NV12 entre el programa y la camara virtual, sobre un archivo
// mapeado en memoria. Un solo escritor; varios lectores, tambien en otras sesiones.
#pragma once
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace wcu {

struct Nv12View {
    const uint8_t* y;
    const uint8_t* uv;
    uint32_t width, height, stride;
};

struct Nv12Frame {
    uint32_t width = 0, height = 0;
    std::vector<uint8_t> data;  // stride == width
    Nv12View View() const {
        return {data.data(), data.data() + size_t(width) * height, width, height, width};
    }
};

struct BusLimits {
    uint32_t maxWidth, maxHeight, maxFps;
};

namespace detail {
struct BusMapping;
}

class FrameBusWriter {
public:
    static std::optional<FrameBusWriter> Create(const std::wstring& path, BusLimits limits);
    FrameBusWriter(FrameBusWriter&&) noexcept;
    FrameBusWriter& operator=(FrameBusWriter&&) noexcept;
    ~FrameBusWriter();

    // false si el fotograma esta vacio, tiene dimensiones impares o no cabe.
    bool Write(const Nv12View& frame, uint64_t nowMs);

private:
    explicit FrameBusWriter(std::unique_ptr<detail::BusMapping> mapping);
    std::unique_ptr<detail::BusMapping> mapping_;
};

class FrameBusReader {
public:
    static std::optional<FrameBusReader> Open(const std::wstring& path);
    FrameBusReader(FrameBusReader&&) noexcept;
    FrameBusReader& operator=(FrameBusReader&&) noexcept;
    ~FrameBusReader();

    BusLimits Limits() const;
    // false si no hay fotograma, esta caducado o no se pudo copiar entero.
    bool ReadLatest(Nv12Frame& out, uint64_t nowMs, uint64_t staleAfterMs = 1000);

private:
    explicit FrameBusReader(std::unique_ptr<detail::BusMapping> mapping);
    std::unique_ptr<detail::BusMapping> mapping_;
};

std::wstring DefaultBusPath();  // %ProgramData%\WebcamUsb\frames.bin

}  // namespace wcu
