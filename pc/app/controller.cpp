#include "app/controller.h"

#include <algorithm>

namespace wcu {

const CameraInfo* Controller::Camera() const {
    for (const CameraInfo& camera : caps_.cameras)
        if (camera.id == settings_.cameraId && !camera.modes.empty()) return &camera;
    return nullptr;
}

std::optional<std::string> Controller::NextCamera() const {
    const size_t count = caps_.cameras.size();
    for (size_t i = 0; i < count; ++i) {
        if (caps_.cameras[i].id != settings_.cameraId) continue;
        for (size_t step = 1; step < count; ++step) {
            const CameraInfo& other = caps_.cameras[(i + step) % count];
            if (!other.modes.empty()) return other.id;
        }
    }
    return std::nullopt;
}

std::vector<std::pair<uint16_t, uint16_t>> Controller::Sizes() const {
    std::vector<std::pair<uint16_t, uint16_t>> sizes;
    if (const CameraInfo* camera = Camera()) {
        for (const Mode& mode : camera->modes) {
            const std::pair size{mode.width, mode.height};
            if (std::find(sizes.begin(), sizes.end(), size) == sizes.end()) sizes.push_back(size);
        }
    }
    return sizes;
}

std::vector<uint8_t> Controller::Rates() const {
    std::vector<uint8_t> rates;
    if (const CameraInfo* camera = Camera()) {
        for (const Mode& mode : camera->modes)
            if (mode.width == settings_.width && mode.height == settings_.height)
                rates.push_back(mode.fps);
    }
    return rates;
}

bool Controller::Supports(uint16_t width, uint16_t height, uint8_t fps) const {
    const CameraInfo* camera = Camera();
    return camera && std::find(camera->modes.begin(), camera->modes.end(),
                               Mode{width, height, fps}) != camera->modes.end();
}

std::optional<StartRequest> Controller::Apply(StartRequest request) {
    settings_.cameraId = request.cameraId;
    settings_.width = request.width;
    settings_.height = request.height;
    settings_.fps = request.fps;
    settings_.bitrate = request.bitrate;
    FitControls();
    if (sent_ == request) return std::nullopt;
    sent_ = request;
    return request;
}

std::optional<StartRequest> Controller::OnCaps(const Caps& caps) {
    caps_ = caps;
    BusLimits& limits = settings_.limits;
    for (const CameraInfo& camera : caps.cameras) {
        for (const Mode& mode : camera.modes) {
            if (mode.width > limits.maxWidth || mode.height > limits.maxHeight ||
                mode.fps > limits.maxFps) {
                limits.maxWidth = std::max<uint32_t>(limits.maxWidth, mode.width);
                limits.maxHeight = std::max<uint32_t>(limits.maxHeight, mode.height);
                limits.maxFps = std::max<uint32_t>(limits.maxFps, mode.fps);
                needsRestart_ = true;
            }
        }
    }
    const auto request = ChooseStart(settings_, caps_);
    return request ? Apply(*request) : std::nullopt;
}

std::optional<StartRequest> Controller::SelectCamera(const std::string& id) {
    const bool known = std::any_of(caps_.cameras.begin(), caps_.cameras.end(),
                                   [&](const CameraInfo& c) {
                                       return c.id == id && !c.modes.empty();
                                   });
    if (!known || id == settings_.cameraId) return std::nullopt;
    Settings wanted = settings_;
    wanted.cameraId = id;
    auto request = ChooseStart(wanted, caps_);
    if (!request) return std::nullopt;
    if (request->width != settings_.width || request->height != settings_.height ||
        request->fps != settings_.fps)
        request->bitrate = DefaultBitrate(request->width, request->height, request->fps);
    torch_ = false;
    return Apply(*request);
}

std::optional<StartRequest> Controller::SelectSize(uint16_t width, uint16_t height) {
    const CameraInfo* camera = Camera();
    if (!camera) return std::nullopt;
    // Se conservan los fps si se puede; si no, los mas altos por debajo.
    const Mode* best = nullptr;
    for (const Mode& mode : camera->modes) {
        if (mode.width != width || mode.height != height) continue;
        const bool fits = mode.fps <= settings_.fps;
        const bool bestFits = best && best->fps <= settings_.fps;
        if (!best || (fits && (!bestFits || mode.fps > best->fps)) ||
            (!fits && !bestFits && mode.fps < best->fps))
            best = &mode;
    }
    if (!best) return std::nullopt;
    return Apply({settings_.cameraId, width, height, best->fps,
                  DefaultBitrate(width, height, best->fps)});
}

std::optional<StartRequest> Controller::SelectFps(uint8_t fps) {
    if (!Supports(settings_.width, settings_.height, fps)) return std::nullopt;
    const uint32_t bitrate = fps == settings_.fps
                                 ? settings_.bitrate
                                 : DefaultBitrate(settings_.width, settings_.height, fps);
    return Apply({settings_.cameraId, settings_.width, settings_.height, fps, bitrate});
}

std::optional<StartRequest> Controller::SelectBitrate(uint32_t bitsPerSecond) {
    const uint32_t bitrate = std::clamp(bitsPerSecond, kMinBitrate, kMaxBitrate);
    if (!Camera()) {
        settings_.bitrate = bitrate;
        return std::nullopt;
    }
    return Apply(
        {settings_.cameraId, settings_.width, settings_.height, settings_.fps, bitrate});
}

void Controller::FitControls() {
    const CameraInfo* camera = Camera();
    if (!camera) return;
    settings_.zoom = std::clamp(settings_.zoom, camera->zoomMin,
                                std::max(camera->zoomMin, camera->zoomMax));
    settings_.ev = std::clamp(settings_.ev, camera->evMin,
                              std::max(camera->evMin, camera->evMax));
    focusLocked_ = focusLocked_ && camera->focusLock;
    torch_ = torch_ && camera->torch;
}

Controls Controller::CurrentControls() const {
    return {settings_.zoom, settings_.ev, focusLocked_, torch_};
}

Controls Controller::SetZoom(float zoom) {
    settings_.zoom = zoom;
    FitControls();
    return CurrentControls();
}

Controls Controller::SetEv(int32_t ev) {
    settings_.ev = ev;
    FitControls();
    return CurrentControls();
}

Controls Controller::SetFocusLocked(bool locked) {
    focusLocked_ = locked;
    FitControls();
    return CurrentControls();
}

Controls Controller::SetTorch(bool on) {
    torch_ = on;
    FitControls();
    return CurrentControls();
}

}  // namespace wcu
