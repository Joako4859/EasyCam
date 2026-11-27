#include <windows.h>

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <memory>
#include <mutex>
#include <vector>

#include "app/session.h"
#include "check.h"

using namespace wcu;
using namespace std::chrono_literals;
using Bytes = std::vector<uint8_t>;

namespace {

std::mutex g_mutex;
std::condition_variable g_changed;

// Una conexion simulada: la prueba escribe lo que "envia el celular".
struct Link {
    std::deque<uint8_t> incoming;
    bool closedByPhone = false;
    bool destroyed = false;
    MessageReader reader;
    std::vector<Message> written;
};

struct FakeTransport : ITransport {
    std::shared_ptr<Link> link;
    explicit FakeTransport(std::shared_ptr<Link> l) : link(std::move(l)) {}
    ~FakeTransport() override {
        std::lock_guard lock(g_mutex);
        link->destroyed = true;
        g_changed.notify_all();
    }
    int Read(std::span<uint8_t> buffer, int timeoutMs) override {
        std::unique_lock lock(g_mutex);
        g_changed.wait_for(lock, std::chrono::milliseconds(timeoutMs),
                           [&] { return !link->incoming.empty() || link->closedByPhone; });
        if (link->incoming.empty()) return link->closedByPhone ? -1 : 0;
        size_t count = std::min(buffer.size(), link->incoming.size());
        std::copy_n(link->incoming.begin(), count, buffer.begin());
        link->incoming.erase(link->incoming.begin(), link->incoming.begin() + count);
        return int(count);
    }
    bool Write(std::span<const uint8_t> bytes) override {
        std::lock_guard lock(g_mutex);
        link->reader.Feed(bytes);
        while (auto message = link->reader.Next()) link->written.push_back(*message);
        g_changed.notify_all();
        return true;
    }
};

struct Phone {
    std::vector<std::shared_ptr<Link>> links;
    std::vector<LinkState> states;
    std::vector<Caps> caps;
    std::vector<VideoConfig> configs;
    std::vector<VideoFrame> frames;
    std::vector<Status> statuses;

    TransportFactory Factory() {
        return [this](LinkState&) -> std::unique_ptr<ITransport> {
            std::lock_guard lock(g_mutex);
            links.push_back(std::make_shared<Link>());
            g_changed.notify_all();
            return std::make_unique<FakeTransport>(links.back());
        };
    }

    SessionEvents Events() {
        auto record = [](auto& list) {
            return [&list](const auto& value) {
                std::lock_guard lock(g_mutex);
                list.push_back(value);
                g_changed.notify_all();
            };
        };
        return {record(states), record(caps), record(configs), record(frames), record(statuses)};
    }

    template <class Predicate>
    bool Wait(Predicate predicate, std::chrono::milliseconds limit = 2000ms) {
        std::unique_lock lock(g_mutex);
        return g_changed.wait_for(lock, limit, predicate);
    }

    std::shared_ptr<Link> LinkAt(size_t index, std::chrono::milliseconds limit = 2000ms) {
        if (!Wait([&] { return links.size() > index; }, limit)) return nullptr;
        std::lock_guard lock(g_mutex);
        return links[index];
    }

    void Send(const std::shared_ptr<Link>& link, const Bytes& bytes) {
        std::lock_guard lock(g_mutex);
        link->incoming.insert(link->incoming.end(), bytes.begin(), bytes.end());
        g_changed.notify_all();
    }
    void Send(const std::shared_ptr<Link>& link, const Message& message) {
        Send(link, Encode(message));
    }
    void Close(const std::shared_ptr<Link>& link) {
        std::lock_guard lock(g_mutex);
        link->closedByPhone = true;
        g_changed.notify_all();
    }

    // Llamar con el candado tomado (dentro de un predicado).
    static size_t Count(const Link& link, MsgType type) {
        return std::count_if(link.written.begin(), link.written.end(),
                             [type](const Message& m) { return m.type == type; });
    }
    bool Wrote(const std::shared_ptr<Link>& link, MsgType type, size_t times = 1) {
        return Wait([&] { return Count(*link, type) >= times; });
    }
    bool Saw(LinkState state) {
        return Wait([&] { return std::find(states.begin(), states.end(), state) != states.end(); },
                    3000ms);
    }
};

const StartRequest kStart{"1", 1920, 1080, 30, 16000000};
const Controls kControls{2.0f, 1, false, false};
const Hello kPhone{1, 1};

#define REQUIRE(...)      \
    do {                  \
        CHECK(__VA_ARGS__); \
        if (!(__VA_ARGS__)) return; \
    } while (0)

void greets_and_forwards() {
    Phone phone;
    Session session(phone.Factory(), phone.Events(), 50);
    session.Start();
    auto link = phone.LinkAt(0);
    REQUIRE(link != nullptr);
    CHECK(phone.Wrote(link, MsgType::Hello));
    {
        std::lock_guard lock(g_mutex);
        CHECK(!link->written.empty() && Parse<Hello>(link->written[0]) == Hello{1, 2});
    }
    phone.Send(link, ToMessage(kPhone));
    CHECK(phone.Saw(LinkState::Connected));

    session.SendStart(kStart);
    CHECK(phone.Wrote(link, MsgType::Start));
    session.SendControls(kControls);
    CHECK(phone.Wrote(link, MsgType::Controls));
    session.RequestKeyframe();
    CHECK(phone.Wrote(link, MsgType::Keyframe));

    const Caps caps{{CameraInfo{"1", 0, 1, 4, -6, 6, 0.5f, false, false, {{1920, 1080, 30}}}}};
    const VideoConfig config{1920, 1080, 30, {1, 2}};
    const VideoFrame frame{7, true, {3, 4}};
    const Status status{2, "x"};
    phone.Send(link, ToMessage(caps));
    phone.Send(link, ToMessage(config));
    phone.Send(link, ToMessage(frame));
    phone.Send(link, ToMessage(status));
    CHECK(phone.Wait([&] { return !phone.statuses.empty(); }));
    std::lock_guard lock(g_mutex);
    CHECK(phone.caps.size() == 1 && phone.caps[0] == caps);
    CHECK(phone.configs.size() == 1 && phone.configs[0] == config);
    CHECK(phone.frames.size() == 1 && phone.frames[0] == frame);
    CHECK(phone.statuses[0] == status);
}

void version_mismatch() {
    Phone phone;
    Session session(phone.Factory(), phone.Events(), 50);
    session.SendStart(kStart);
    session.Start();
    auto link = phone.LinkAt(0);
    REQUIRE(link != nullptr);
    phone.Send(link, ToMessage(Hello{2, 1}));
    CHECK(phone.Saw(LinkState::VersionMismatch));
    CHECK(phone.Wait([&] { return link->destroyed; }));
    std::lock_guard lock(g_mutex);
    CHECK(Phone::Count(*link, MsgType::Start) == 0);
    CHECK(std::find(phone.states.begin(), phone.states.end(), LinkState::Connected) ==
          phone.states.end());
}

void drop_mid_message() {
    Phone phone;
    Session session(phone.Factory(), phone.Events(), 50);
    session.SendStart(kStart);
    session.SendControls(kControls);
    session.Start();
    auto first = phone.LinkAt(0);
    REQUIRE(first != nullptr);
    phone.Send(first, ToMessage(kPhone));
    CHECK(phone.Wrote(first, MsgType::Start));
    const Bytes frame = Encode(ToMessage(VideoFrame{1, true, {1, 2, 3, 4}}));
    phone.Send(first, Bytes(frame.begin(), frame.begin() + 3));
    phone.Close(first);

    auto second = phone.LinkAt(1);
    REQUIRE(second != nullptr);
    // El resto no se pega a la conexion nueva.
    phone.Send(second, ToMessage(kPhone));
    CHECK(phone.Wrote(second, MsgType::Start));
    CHECK(phone.Wrote(second, MsgType::Controls));
    std::lock_guard lock(g_mutex);
    CHECK(phone.frames.empty());
    for (const Message& m : second->written) {
        if (m.type == MsgType::Start) CHECK(Parse<StartRequest>(m) == kStart);
        if (m.type == MsgType::Controls) CHECK(Parse<Controls>(m) == kControls);
    }
}

void silence() {
    Phone phone;
    Session session(phone.Factory(), phone.Events(), 50);
    session.SendStart(kStart);
    session.Start();
    auto first = phone.LinkAt(0);
    REQUIRE(first != nullptr);
    phone.Send(first, ToMessage(kPhone));
    CHECK(phone.Wrote(first, MsgType::Start));
    const ULONGLONG begin = GetTickCount64();
    CHECK(phone.LinkAt(1, 3000ms) != nullptr);
    const ULONGLONG elapsed = GetTickCount64() - begin;
    CHECK(elapsed >= 1700 && elapsed < 2500);
}

void idle_without_start_is_fine() {
    Phone phone;
    Session session(phone.Factory(), phone.Events(), 50);
    session.Start();
    auto first = phone.LinkAt(0);
    REQUIRE(first != nullptr);
    phone.Send(first, ToMessage(kPhone));
    CHECK(phone.Saw(LinkState::Connected));
    CHECK(phone.LinkAt(1, 2600ms) == nullptr);
}

void no_hello_means_app_not_running() {
    Phone phone;
    Session session(phone.Factory(), phone.Events(), 50);
    session.Start();
    auto first = phone.LinkAt(0);
    REQUIRE(first != nullptr);
    CHECK(phone.Saw(LinkState::AppNotRunning));
    CHECK(phone.LinkAt(1, 3000ms) != nullptr);
}

void closed_before_hello() {
    Phone phone;
    Session session(phone.Factory(), phone.Events(), 50);
    session.Start();
    auto first = phone.LinkAt(0);
    REQUIRE(first != nullptr);
    phone.Close(first);
    CHECK(phone.Saw(LinkState::AppNotRunning));
    CHECK(phone.LinkAt(1) != nullptr);
}

void bad_length() {
    Phone phone;
    Session session(phone.Factory(), phone.Events(), 50);
    session.Start();
    auto first = phone.LinkAt(0);
    REQUIRE(first != nullptr);
    phone.Send(first, ToMessage(kPhone));
    CHECK(phone.Saw(LinkState::Connected));
    phone.Send(first, Bytes{0xFF, 0xFF, 0xFF, 0xFF, 8});
    CHECK(phone.Wait([&] { return first->destroyed; }));
    CHECK(phone.LinkAt(1) != nullptr);
}

void stop_is_quick_without_device() {
    std::vector<LinkState> states;
    TransportFactory none = [](LinkState& why) -> std::unique_ptr<ITransport> {
        why = LinkState::Unauthorized;
        return nullptr;
    };
    SessionEvents events;
    events.onState = [&](LinkState s) {
        std::lock_guard lock(g_mutex);
        states.push_back(s);
    };
    Session session(none, events, 5000);
    session.Start();
    Sleep(200);
    const ULONGLONG begin = GetTickCount64();
    session.Stop();
    CHECK(GetTickCount64() - begin < 1000);
    CHECK(states.size() == 1 && states[0] == LinkState::Unauthorized);
    session.Stop();  // repetir no hace nada
}

void state_is_reported_only_when_it_changes() {
    std::vector<LinkState> states;
    int calls = 0;
    TransportFactory none = [&](LinkState& why) -> std::unique_ptr<ITransport> {
        ++calls;
        why = LinkState::NoDevice;
        return nullptr;
    };
    SessionEvents events;
    events.onState = [&](LinkState s) { states.push_back(s); };
    Session session(none, events, 10);
    session.Start();
    Sleep(300);
    session.Stop();
    CHECK(calls > 3);
    CHECK(states.size() == 1);
}

}  // namespace

int main() {
    greets_and_forwards();
    version_mismatch();
    drop_mid_message();
    silence();
    idle_without_start_is_fine();
    no_hello_means_app_not_running();
    closed_before_hello();
    bad_length();
    stop_is_quick_without_device();
    state_is_reported_only_when_it_changes();
    return check_result();
}
