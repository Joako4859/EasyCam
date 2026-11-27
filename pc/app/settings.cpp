#include "app/settings.h"

#include <windows.h>

#include <shlobj.h>

#include <algorithm>
#include <charconv>
#include <cmath>
#include <format>
#include <fstream>
#include <tuple>

namespace wcu {
namespace {

template <class Number>
bool Parse(const std::string& text, Number& value, Number min, Number max) {
    Number parsed{};
    const char* end = text.data() + text.size();
    const auto result = std::from_chars(text.data(), end, parsed);
    if (result.ec != std::errc() || result.ptr != end) return false;
    if (!(parsed >= min && parsed <= max)) return false;  // tambien descarta NaN
    value = parsed;
    return true;
}

const CameraInfo* PickCamera(const Settings& settings, const Caps& caps) {
    const CameraInfo* front = nullptr;
    const CameraInfo* first = nullptr;
    for (const CameraInfo& camera : caps.cameras) {
        if (camera.modes.empty()) continue;
        if (camera.id == settings.cameraId) return &camera;
        if (!front && camera.facing == 0) front = &camera;
        if (!first) first = &camera;
    }
    return front ? front : first;
}

auto Size(const Mode& m) { return std::tuple(uint32_t(m.width) * m.height, m.fps); }

}  // namespace

Settings LoadSettings(const std::filesystem::path& path) {
    Settings s;
    std::ifstream file(path, std::ios::binary);
    std::string line;
    while (std::getline(file, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        const size_t equals = line.find('=');
        if (equals == std::string::npos) continue;
        const std::string key = line.substr(0, equals);
        const std::string value = line.substr(equals + 1);
        uint32_t number = 0;
        if (key == "camera" && value.size() <= 255) {
            s.cameraId = value;
        } else if (key == "width") {
            Parse<uint16_t>(value, s.width, 160, 3840);
        } else if (key == "height") {
            Parse<uint16_t>(value, s.height, 120, 2160);
        } else if (key == "fps") {
            Parse<uint8_t>(value, s.fps, 1, 120);
        } else if (key == "bitrate" && Parse<uint32_t>(value, number, 1, UINT32_MAX)) {
            s.bitrate = std::clamp(number, kMinBitrate, kMaxBitrate);
        } else if (key == "rotation" && Parse<uint32_t>(value, number, 0, 270) &&
                   number % 90 == 0) {
            s.rotation = Rotation(number / 90);
        } else if (key == "mirror" && (value == "0" || value == "1")) {
            s.mirror = value == "1";
        } else if (key == "zoom") {
            Parse<float>(value, s.zoom, 0.1f, 100.0f);
        } else if (key == "ev") {
            Parse<int32_t>(value, s.ev, -100, 100);
        } else if (key == "maxWidth") {
            Parse<uint32_t>(value, s.limits.maxWidth, 1920, 3840);
        } else if (key == "maxHeight") {
            Parse<uint32_t>(value, s.limits.maxHeight, 1080, 2160);
        } else if (key == "maxFps") {
            Parse<uint32_t>(value, s.limits.maxFps, 30, 120);
        }
    }
    return s;
}

void SaveSettings(const std::filesystem::path& path, const Settings& s) {
    std::error_code ignored;
    std::filesystem::create_directories(path.parent_path(), ignored);
    std::filesystem::path temporary = path;
    temporary += L".tmp";
    {
        std::ofstream file(temporary, std::ios::binary | std::ios::trunc);
        file << std::format(
            "camera={}\nwidth={}\nheight={}\nfps={}\nbitrate={}\nrotation={}\nmirror={}\n"
            "zoom={}\nev={}\nmaxWidth={}\nmaxHeight={}\nmaxFps={}\n",
            s.cameraId, s.width, s.height, uint32_t(s.fps), s.bitrate, int(s.rotation) * 90,
            s.mirror ? 1 : 0, s.zoom, s.ev, s.limits.maxWidth, s.limits.maxHeight,
            s.limits.maxFps);
        if (!file) return;  // se conserva el archivo anterior
    }
    std::filesystem::rename(temporary, path, ignored);
}

std::filesystem::path DefaultSettingsPath() {
    PWSTR folder = nullptr;
    std::filesystem::path base = L".";
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &folder)))
        base = folder;
    CoTaskMemFree(folder);
    return base / L"WebcamUsb" / L"settings.ini";
}

uint32_t DefaultBitrate(uint16_t width, uint16_t height, uint8_t fps) {
    const uint32_t pixels = uint32_t(width) * height;
    if (pixels <= 1280 * 720) return 8'000'000;
    if (pixels <= 1920 * 1080) return fps > 30 ? 24'000'000 : 16'000'000;
    if (pixels <= 2560 * 1440) return 28'000'000;
    return 40'000'000;
}

std::optional<StartRequest> ChooseStart(const Settings& settings, const Caps& caps) {
    const CameraInfo* camera = PickCamera(settings, caps);
    if (!camera) return std::nullopt;

    const Mode* exact = nullptr;
    const Mode* below = nullptr;
    const Mode* smallest = nullptr;
    for (const Mode& mode : camera->modes) {
        if (mode.width == settings.width && mode.height == settings.height &&
            mode.fps == settings.fps)
            exact = &mode;
        if (mode.width <= settings.width && mode.height <= settings.height &&
            mode.fps <= settings.fps && (!below || Size(mode) > Size(*below)))
            below = &mode;
        if (!smallest || Size(mode) < Size(*smallest)) smallest = &mode;
    }
    const Mode* mode = exact ? exact : below ? below : smallest;
    return StartRequest{camera->id, mode->width, mode->height, mode->fps,
                        std::clamp(settings.bitrate, kMinBitrate, kMaxBitrate)};
}

}  // namespace wcu
