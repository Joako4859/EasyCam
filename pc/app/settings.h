// Ultima configuracion usada, guardada en %LOCALAPPDATA%\WebcamUsb\settings.ini.
#pragma once
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>

#include "common/framebus.h"
#include "common/image.h"
#include "common/protocol.h"

namespace wcu {

constexpr uint32_t kMinBitrate = 4'000'000;
constexpr uint32_t kMaxBitrate = 60'000'000;

struct Settings {
    std::string cameraId;  // vacio: la frontal
    uint16_t width = 1920, height = 1080;
    uint8_t fps = 30;
    uint32_t bitrate = 16'000'000;
    Rotation rotation = Rotation::R0;
    bool mirror = false;
    float zoom = 1;
    int32_t ev = 0;
    BusLimits limits{1920, 1080, 30};  // lo maximo que ofrece la camara virtual

    bool operator==(const Settings& o) const {
        return cameraId == o.cameraId && width == o.width && height == o.height &&
               fps == o.fps && bitrate == o.bitrate && rotation == o.rotation &&
               mirror == o.mirror && zoom == o.zoom && ev == o.ev &&
               limits.maxWidth == o.limits.maxWidth && limits.maxHeight == o.limits.maxHeight &&
               limits.maxFps == o.limits.maxFps;
    }
};

// Lo que falte o no sea valido queda con su valor inicial.
Settings LoadSettings(const std::filesystem::path& path);
void SaveSettings(const std::filesystem::path& path, const Settings& settings);
std::filesystem::path DefaultSettingsPath();

uint32_t DefaultBitrate(uint16_t width, uint16_t height, uint8_t fps);

// Camara guardada, o la frontal, o la primera; modo guardado, o el mayor que no lo supere,
// o el menor. Vacio si ninguna camara tiene modos.
std::optional<StartRequest> ChooseStart(const Settings& settings, const Caps& caps);

}  // namespace wcu
