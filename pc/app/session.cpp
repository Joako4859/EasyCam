#include "app/session.h"

#include <chrono>
#include <vector>

namespace wcu {
namespace {

using Clock = std::chrono::steady_clock;

constexpr auto kHelloLimit = std::chrono::seconds(2);
constexpr auto kSilenceLimit = std::chrono::seconds(2);
constexpr int kReadWaitMs = 20;  // tambien es la espera maxima para enviar un control
constexpr uint8_t kPcRole = 2;

}  // namespace

Session::Session(TransportFactory factory, SessionEvents events, int retryMs)
    : factory_(std::move(factory)), events_(std::move(events)), retryMs_(retryMs) {}

Session::~Session() { Stop(); }

void Session::Start() {
    if (thread_.joinable()) return;
    running_ = true;
    thread_ = std::thread([this] { Run(); });
}

void Session::Stop() {
    {
        std::lock_guard lock(mutex_);
        running_ = false;
    }
    wake_.notify_all();
    if (thread_.joinable()) thread_.join();
}

void Session::SendStart(const StartRequest& request) {
    std::lock_guard lock(mutex_);
    start_ = request;
    if (connected_) outbox_.push_back(ToMessage(request));
}

void Session::SendControls(const Controls& controls) {
    std::lock_guard lock(mutex_);
    controls_ = controls;
    if (connected_) outbox_.push_back(ToMessage(controls));
}

void Session::RequestKeyframe() {
    std::lock_guard lock(mutex_);
    if (connected_) outbox_.push_back({MsgType::Keyframe, {}});
}

void Session::Report(LinkState state) {
    if (reported_ == state) return;
    reported_ = state;
    if (events_.onState) events_.onState(state);
}

void Session::Run() {
    while (running_) {
        LinkState why = LinkState::NoDevice;
        if (auto transport = factory_(why)) {
            Serve(*transport);
        } else if (running_) {
            Report(why);
        }
        std::unique_lock lock(mutex_);
        connected_ = false;
        outbox_.clear();
        wake_.wait_for(lock, std::chrono::milliseconds(retryMs_), [this] { return !running_; });
    }
}

// Atiende una conexion hasta que se corte, calle o deje de servir.
void Session::Serve(ITransport& transport) {
    if (!transport.Write(Encode(ToMessage(Hello{kProtocolVersion, kPcRole})))) {
        Report(LinkState::AppNotRunning);
        return;
    }

    MessageReader reader;
    std::vector<uint8_t> buffer(1 << 18);
    bool greeted = false;
    const auto opened = Clock::now();
    auto lastData = opened;
    bool expectingData = false;

    while (running_) {
        std::deque<Message> pending;
        {
            std::lock_guard lock(mutex_);
            pending.swap(outbox_);
        }
        for (const Message& message : pending) {
            if (message.type == MsgType::Start && !expectingData) {
                expectingData = true;
                lastData = Clock::now();
            }
            if (!transport.Write(Encode(message))) return;
        }

        const int count = transport.Read(buffer, kReadWaitMs);
        if (count < 0) break;
        const auto now = Clock::now();
        if (count > 0) {
            lastData = now;
            const bool valid = reader.Feed({buffer.data(), size_t(count)});
            while (auto message = reader.Next()) {
                if (!greeted) {
                    const auto hello = Parse<Hello>(*message);
                    if (!hello) return;
                    if (hello->version != kProtocolVersion) {
                        Report(LinkState::VersionMismatch);
                        return;
                    }
                    greeted = true;
                    {
                        std::lock_guard lock(mutex_);
                        connected_ = true;
                        outbox_.clear();
                        if (start_) outbox_.push_back(ToMessage(*start_));
                        if (controls_) outbox_.push_back(ToMessage(*controls_));
                    }
                    Report(LinkState::Connected);
                    continue;
                }
                switch (message->type) {
                    case MsgType::Caps:
                        if (auto caps = Parse<Caps>(*message); caps && events_.onCaps)
                            events_.onCaps(*caps);
                        break;
                    case MsgType::Config:
                        if (auto config = Parse<VideoConfig>(*message); config && events_.onConfig)
                            events_.onConfig(*config);
                        break;
                    case MsgType::Frame:
                        if (auto frame = Parse<VideoFrame>(*message); frame && events_.onFrame)
                            events_.onFrame(std::move(*frame));
                        break;
                    case MsgType::Status:
                        if (auto status = Parse<Status>(*message); status && events_.onStatus)
                            events_.onStatus(*status);
                        break;
                    default: break;
                }
            }
            if (!valid) return;
        }
        if (!greeted && now - opened >= kHelloLimit) break;
        if (greeted && expectingData && now - lastData >= kSilenceLimit) return;
    }
    if (!greeted && running_) Report(LinkState::AppNotRunning);
}

}  // namespace wcu
