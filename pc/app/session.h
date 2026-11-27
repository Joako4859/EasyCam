// Conversacion con la app del celular, con reconexion automatica.
#pragma once
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <thread>

#include "common/protocol.h"

namespace wcu {

enum class LinkState { NoDevice, Unauthorized, AppNotRunning, VersionMismatch, Connected };

struct ITransport {
    virtual ~ITransport() = default;
    // >0 bytes leidos, 0 sin datos todavia, -1 conexion cerrada.
    virtual int Read(std::span<uint8_t> buffer, int timeoutMs) = 0;
    virtual bool Write(std::span<const uint8_t> bytes) = 0;
};

// Devuelve null y explica en why por que no hay conexion.
using TransportFactory = std::function<std::unique_ptr<ITransport>(LinkState& why)>;

// Se llaman desde el hilo de la sesion.
struct SessionEvents {
    std::function<void(LinkState)> onState;
    std::function<void(const Caps&)> onCaps;
    std::function<void(const VideoConfig&)> onConfig;
    std::function<void(VideoFrame)> onFrame;
    std::function<void(const Status&)> onStatus;
};

class Session {
public:
    Session(TransportFactory factory, SessionEvents events, int retryMs = 1000);
    ~Session();

    void Start();
    void Stop();

    // Seguros desde cualquier hilo. El ultimo START y CONTROLS se repiten al reconectar.
    void SendStart(const StartRequest& request);
    void SendControls(const Controls& controls);
    void RequestKeyframe();

private:
    void Run();
    void Serve(ITransport& transport);
    void Report(LinkState state);

    TransportFactory factory_;
    SessionEvents events_;
    const int retryMs_;

    std::mutex mutex_;
    std::condition_variable wake_;
    std::optional<StartRequest> start_;
    std::optional<Controls> controls_;
    std::deque<Message> outbox_;
    bool connected_ = false;
    std::atomic<bool> running_{false};
    std::optional<LinkState> reported_;
    std::thread thread_;
};

}  // namespace wcu
