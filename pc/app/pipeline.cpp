#include "app/pipeline.h"

#include <windows.h>

#include <vector>

#include "app/decoder.h"

namespace wcu {

Pipeline::Pipeline(FrameBusWriter& bus, std::function<void()> requestKeyframe)
    : bus_(bus), requestKeyframe_(std::move(requestKeyframe)) {
    thread_ = std::thread([this] { Run(); });
    // Crear el decodificador tarda unos 300 ms; si llegaran fotogramas entretanto se
    // perderian, incluido el primer fotograma clave.
    started_.wait();
}

Pipeline::~Pipeline() {
    {
        std::lock_guard lock(mutex_);
        stop_ = true;
    }
    wake_.notify_all();
    thread_.join();
}

void Pipeline::OnConfig(const VideoConfig& config) {
    {
        std::lock_guard lock(mutex_);
        queue_.Clear();  // lo pendiente pertenece a la configuracion anterior
        config_ = config;
        work_ = true;
    }
    wake_.notify_all();
}

void Pipeline::OnFrame(VideoFrame frame) {
    bytes_ += frame.data.size();
    bool needsKey = false;
    {
        std::lock_guard lock(mutex_);
        needsKey = queue_.Push(std::move(frame));
        work_ = true;
    }
    wake_.notify_all();
    if (needsKey && requestKeyframe_) requestKeyframe_();
}

void Pipeline::SetTransform(Rotation rotation, bool mirror) {
    std::lock_guard lock(mutex_);
    rotation_ = rotation;
    mirror_ = mirror;
}

void Pipeline::SetPreview(std::function<void(const Nv12Frame&)> preview) {
    std::lock_guard lock(mutex_);
    preview_ = std::move(preview);
}

Stats Pipeline::TakeStats() {
    const auto now = std::chrono::steady_clock::now();
    const double seconds = std::chrono::duration<double>(now - since_).count();
    since_ = now;
    const uint64_t frames = frames_.exchange(0);
    const uint64_t bytes = bytes_.exchange(0);
    if (seconds <= 0) return {0, 0, queue_.Dropped()};
    return {frames / seconds, bytes * 8 / seconds / 1e6, queue_.Dropped()};
}

void Pipeline::Run() {
    const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    {
        auto decoder = H264Decoder::Create();
        started_.count_down();
        std::optional<VideoConfig> active;
        bool ready = false;
        bool waitingForKey = true;
        std::vector<Nv12Frame> decoded;
        Nv12Frame transformed;

        for (;;) {
            std::optional<VideoConfig> config;
            std::optional<VideoFrame> frame;
            {
                std::unique_lock lock(mutex_);
                wake_.wait(lock, [this] { return work_ || stop_; });
                if (stop_) break;
                config = std::exchange(config_, std::nullopt);
                if (!config) {
                    frame = queue_.Pop();
                    if (!frame) work_ = false;
                }
            }
            if (config) {
                active = config;
                ready = decoder && decoder->Configure(*active);
                waitingForKey = true;
                continue;
            }
            if (!frame) continue;
            if (waitingForKey && !frame->key) continue;

            if (decoder) decoder->Recycle(decoded);
            if (!ready || !decoder->Decode(*frame, decoded)) {
                // Se empieza de nuevo desde el siguiente fotograma clave.
                ready = decoder && active && decoder->Configure(*active);
                waitingForKey = true;
                queue_.Clear();
                if (requestKeyframe_) requestKeyframe_();
                continue;
            }
            waitingForKey = false;

            Rotation rotation;
            bool mirror;
            std::function<void(const Nv12Frame&)> preview;
            {
                std::lock_guard lock(mutex_);
                rotation = rotation_;
                mirror = mirror_;
                preview = preview_;
            }
            for (const Nv12Frame& picture : decoded) {
                const Nv12Frame* output = &picture;
                if (rotation != Rotation::R0 || mirror) {
                    Transform(picture.View(), rotation, mirror, transformed);
                    output = &transformed;
                }
                if (bus_.Write(output->View(), GetTickCount64())) ++frames_;
                if (preview) preview(*output);
            }
        }
    }
    if (SUCCEEDED(com)) CoUninitialize();
}

}  // namespace wcu
