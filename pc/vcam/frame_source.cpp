#include "vcam/frame_source.h"

#include <cstring>

#include "common/image.h"

namespace wcu {

FrameSource::FrameSource(std::wstring busPath) : path_(std::move(busPath)) {}

void FrameSource::EnsureOpen(uint64_t nowMs) {
    if (reader_) return;
    if (attempted_ && nowMs - lastAttempt_ < 1000) return;
    attempted_ = true;
    lastAttempt_ = nowMs;
    reader_ = FrameBusReader::Open(path_);
}

BusLimits FrameSource::Limits(uint64_t nowMs) {
    EnsureOpen(nowMs);
    return reader_ ? reader_->Limits() : BusLimits{1920, 1080, 30};
}

void FrameSource::Render(uint32_t width, uint32_t height, uint64_t nowMs, uint8_t* y,
                         uint8_t* uv, long pitch) {
    EnsureOpen(nowMs);

    const Nv12Frame* picture = nullptr;
    if (reader_ && reader_->ReadLatest(received_, nowMs)) {
        if (received_.width == width && received_.height == height) {
            picture = &received_;
        } else {
            FitInto(received_.View(), width, height, scaled_);
            picture = &scaled_;
        }
    } else {
        if (placeholder_.width != width || placeholder_.height != height)
            RenderPlaceholder(width, height, placeholder_);
        picture = &placeholder_;
    }

    const uint8_t* source = picture->data.data();
    for (uint32_t row = 0; row < height; ++row, source += width)
        std::memcpy(y + ptrdiff_t(row) * pitch, source, width);
    for (uint32_t row = 0; row < height / 2; ++row, source += width)
        std::memcpy(uv + ptrdiff_t(row) * pitch, source, width);
}

}  // namespace wcu
