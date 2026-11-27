// De los fotogramas recibidos al bus de la camara virtual, en un hilo propio.
#pragma once
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <functional>
#include <latch>
#include <mutex>
#include <optional>
#include <thread>

#include "app/frame_queue.h"
#include "common/framebus.h"
#include "common/image.h"
#include "common/protocol.h"

namespace wcu {

struct Stats {
    double fps, mbps;    // desde la llamada anterior
    uint64_t dropped;    // total descartados
};

class Pipeline {
public:
    // Requiere Media Foundation iniciado. requestKeyframe puede llamarse desde otros hilos.
    Pipeline(FrameBusWriter& bus, std::function<void()> requestKeyframe);
    ~Pipeline();

    void OnConfig(const VideoConfig& config);
    void OnFrame(VideoFrame frame);
    void SetTransform(Rotation rotation, bool mirror);
    Stats TakeStats();
    // Recibe lo mismo que el navegador, desde el hilo de decodificacion.
    void SetPreview(std::function<void(const Nv12Frame&)> preview);

private:
    void Run();

    FrameBusWriter& bus_;
    const std::function<void()> requestKeyframe_;
    FrameQueue queue_;

    std::mutex mutex_;
    std::condition_variable wake_;
    std::optional<VideoConfig> config_;
    std::function<void(const Nv12Frame&)> preview_;
    Rotation rotation_ = Rotation::R0;
    bool mirror_ = false;
    bool work_ = false;
    bool stop_ = false;

    std::atomic<uint64_t> frames_{0};
    std::atomic<uint64_t> bytes_{0};
    std::chrono::steady_clock::time_point since_ = std::chrono::steady_clock::now();

    std::latch started_{1};  // el decodificador ya existe
    std::thread thread_;
};

}  // namespace wcu
