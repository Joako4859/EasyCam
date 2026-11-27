#include <winsock2.h>
#include <ws2tcpip.h>

#include "app/adb.h"

#include <windows.h>

#include <algorithm>
#include <charconv>
#include <memory>
#include <sstream>

namespace wcu {
namespace {

constexpr uint32_t kAdbTimeoutMs = 5000;

struct Handle {
    HANDLE value = nullptr;
    ~Handle() {
        if (value && value != INVALID_HANDLE_VALUE) CloseHandle(value);
    }
};

class SocketTransport : public ITransport {
public:
    SocketTransport(SOCKET socket, std::filesystem::path adb, std::wstring removeForward)
        : socket_(socket), adb_(std::move(adb)), removeForward_(std::move(removeForward)) {}

    ~SocketTransport() override {
        closesocket(socket_);
        RunProcess(adb_, removeForward_, 2000);
    }

    int Read(std::span<uint8_t> buffer, int timeoutMs) override {
        fd_set readable;
        FD_ZERO(&readable);
        FD_SET(socket_, &readable);
        timeval wait{timeoutMs / 1000, (timeoutMs % 1000) * 1000};
        const int ready = select(0, &readable, nullptr, nullptr, &wait);
        if (ready == 0) return 0;
        if (ready < 0) return -1;
        const int received =
            recv(socket_, reinterpret_cast<char*>(buffer.data()), int(buffer.size()), 0);
        return received > 0 ? received : -1;
    }

    bool Write(std::span<const uint8_t> bytes) override {
        size_t sent = 0;
        while (sent < bytes.size()) {
            const int count = send(socket_, reinterpret_cast<const char*>(bytes.data() + sent),
                                   int(bytes.size() - sent), 0);
            if (count <= 0) return false;
            sent += size_t(count);
        }
        return true;
    }

private:
    SOCKET socket_;
    std::filesystem::path adb_;
    std::wstring removeForward_;
};

SOCKET ConnectLocal(uint16_t port) {
    SOCKET socket = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (socket == INVALID_SOCKET) return INVALID_SOCKET;
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = htons(port);
    inet_pton(AF_INET, "127.0.0.1", &address.sin_addr);
    const BOOL noDelay = TRUE;
    setsockopt(socket, IPPROTO_TCP, TCP_NODELAY, reinterpret_cast<const char*>(&noDelay),
               sizeof(noDelay));
    const DWORD sendTimeout = 2000;
    setsockopt(socket, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char*>(&sendTimeout),
               sizeof(sendTimeout));
    if (connect(socket, reinterpret_cast<const sockaddr*>(&address), sizeof(address)) != 0) {
        closesocket(socket);
        return INVALID_SOCKET;
    }
    return socket;
}

}  // namespace

std::vector<AdbDevice> ParseDevices(std::string_view output) {
    std::vector<AdbDevice> devices;
    std::istringstream lines{std::string(output)};
    std::string line;
    bool listing = false;
    while (std::getline(lines, line)) {
        if (line.starts_with("List of devices attached")) {
            listing = true;
            continue;
        }
        if (!listing || line.starts_with("*")) continue;
        std::istringstream words(line);
        AdbDevice device;
        if (words >> device.serial >> device.state) devices.push_back(std::move(device));
    }
    return devices;
}

std::optional<AdbDevice> PickUsbDevice(const std::vector<AdbDevice>& devices) {
    std::optional<AdbDevice> fallback;
    for (const AdbDevice& device : devices) {
        const std::string& serial = device.serial;
        if (serial.find(':') != std::string::npos || serial.find("._adb") != std::string::npos ||
            serial.starts_with("emulator-"))
            continue;
        if (device.state == "device") return device;
        if (!fallback) fallback = device;
    }
    return fallback;
}

std::optional<std::string> RunProcess(const std::filesystem::path& exe,
                                      const std::wstring& arguments, uint32_t timeoutMs) {
    SECURITY_ATTRIBUTES inherit{sizeof(inherit), nullptr, TRUE};
    Handle read, write, nothing;
    if (!CreatePipe(&read.value, &write.value, &inherit, 1 << 16)) return std::nullopt;
    SetHandleInformation(read.value, HANDLE_FLAG_INHERIT, 0);
    nothing.value = CreateFileW(L"NUL", GENERIC_READ | GENERIC_WRITE,
                                FILE_SHARE_READ | FILE_SHARE_WRITE, &inherit, OPEN_EXISTING, 0,
                                nullptr);

    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    startup.dwFlags = STARTF_USESTDHANDLES;
    startup.hStdInput = nothing.value;
    startup.hStdOutput = write.value;
    startup.hStdError = nothing.value;
    std::wstring command = L"\"" + exe.wstring() + L"\" " + arguments;
    PROCESS_INFORMATION process{};
    if (!CreateProcessW(exe.c_str(), command.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW,
                        nullptr, nullptr, &startup, &process))
        return std::nullopt;
    Handle processHandle{process.hProcess}, threadHandle{process.hThread};
    CloseHandle(write.value);
    write.value = nullptr;

    // No se espera al fin de la tuberia: el demonio de adb la hereda y sigue vivo.
    std::string output;
    auto drain = [&] {
        DWORD available = 0;
        while (PeekNamedPipe(read.value, nullptr, 0, nullptr, &available, nullptr) && available) {
            char buffer[4096];
            DWORD count = 0;
            if (!ReadFile(read.value, buffer, std::min<DWORD>(available, sizeof(buffer)), &count,
                          nullptr) ||
                count == 0)
                break;
            output.append(buffer, count);
        }
    };
    const ULONGLONG deadline = GetTickCount64() + timeoutMs;
    for (;;) {
        const bool exited = WaitForSingleObject(process.hProcess, 10) == WAIT_OBJECT_0;
        drain();
        if (exited) return output;
        if (GetTickCount64() >= deadline) {
            TerminateProcess(process.hProcess, 1);
            return std::nullopt;
        }
    }
}

TransportFactory MakeAdbTransportFactory(std::filesystem::path adbExe) {
    struct State {
        std::string openedFor;
        State() {
            WSADATA data;
            WSAStartup(MAKEWORD(2, 2), &data);
        }
        ~State() { WSACleanup(); }
    };
    auto state = std::make_shared<State>();

    return [adbExe, state](LinkState& why) -> std::unique_ptr<ITransport> {
        why = LinkState::NoDevice;
        const auto listing = RunProcess(adbExe, L"devices", kAdbTimeoutMs);
        if (!listing) return nullptr;
        const auto device = PickUsbDevice(ParseDevices(*listing));
        if (!device) {
            state->openedFor.clear();
            return nullptr;
        }
        if (device->state == "unauthorized") {
            why = LinkState::Unauthorized;
            return nullptr;
        }
        if (device->state != "device") return nullptr;

        why = LinkState::AppNotRunning;
        const std::wstring target =
            L"-s " + std::wstring(device->serial.begin(), device->serial.end()) + L" ";
        if (state->openedFor != device->serial) {
            // La primera vez se abre la app; el usuario toca "Iniciar".
            RunProcess(adbExe, target + L"shell am start -n dev.webcamusb/.MainActivity",
                       kAdbTimeoutMs);
            state->openedFor = device->serial;
        }
        const auto forward = RunProcess(
            adbExe, target + L"forward tcp:0 localabstract:webcamusb", kAdbTimeoutMs);
        if (!forward) return nullptr;
        uint16_t port = 0;
        const auto parsed =
            std::from_chars(forward->data(), forward->data() + forward->size(), port);
        if (parsed.ec != std::errc() || port == 0) return nullptr;

        const std::wstring remove = target + L"forward --remove tcp:" + std::to_wstring(port);
        const SOCKET socket = ConnectLocal(port);
        if (socket == INVALID_SOCKET) {
            RunProcess(adbExe, remove, 2000);
            return nullptr;
        }
        return std::make_unique<SocketTransport>(socket, adbExe, remove);
    };
}

}  // namespace wcu
