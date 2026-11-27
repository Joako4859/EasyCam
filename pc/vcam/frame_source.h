// Lee el bus y dibuja el fotograma en el bufer que pide Windows.
#pragma once
#include <cstdint>
#include <optional>
#include <string>

#include "common/framebus.h"

namespace wcu {

class FrameSource {
public:
    explicit FrameSource(std::wstring busPath);

    BusLimits Limits(uint64_t nowMs);  // 1920x1080 a 30 si no hay archivo

    // Escribe una imagen NV12 de width x height. Sin senal, "SIN SEÑAL".
    void Render(uint32_t width, uint32_t height, uint64_t nowMs, uint8_t* y, uint8_t* uv,
                long pitch);

private:
    void EnsureOpen(uint64_t nowMs);

    std::wstring path_;
    std::optional<FrameBusReader> reader_;
    uint64_t lastAttempt_ = 0;
    bool attempted_ = false;
    Nv12Frame received_, scaled_, placeholder_;
};

}  // namespace wcu
