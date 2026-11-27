#include <windows.h>

#include <string>

#include "app/adb.h"
#include "check.h"

using namespace wcu;

namespace {

void parse_devices() {
    const std::string output =
        "* daemon not running; starting now at tcp:5037\r\n"
        "* daemon started successfully\r\n"
        "List of devices attached\r\n"
        "ABC123XYZ0\tdevice\r\n"
        "ABC123\tunauthorized\r\n"
        "DEF456   offline transport_id:3\r\n"
        "\r\n";
    const auto devices = ParseDevices(output);
    CHECK(devices.size() == 3);
    if (devices.size() != 3) return;
    CHECK(devices[0].serial == "ABC123XYZ0" && devices[0].state == "device");
    CHECK(devices[1].serial == "ABC123" && devices[1].state == "unauthorized");
    CHECK(devices[2].serial == "DEF456" && devices[2].state == "offline");
    CHECK(ParseDevices("List of devices attached\n\n").empty());
    CHECK(ParseDevices("").empty());
    CHECK(ParseDevices("error: cannot connect to daemon\n").empty());
}

void only_usb() {
    std::vector<AdbDevice> network = {{"192.168.1.5:5555", "device"},
                                      {"adb-XYZ._adb-tls-connect._tcp", "device"},
                                      {"adb-XYZ._adb-tls-connect._tcp.", "device"},
                                      {"emulator-5554", "device"}};
    CHECK(!PickUsbDevice(network).has_value());
    network.push_back({"ABC123XYZ0", "device"});
    auto picked = PickUsbDevice(network);
    CHECK(picked && picked->serial == "ABC123XYZ0");
    CHECK(!PickUsbDevice({}).has_value());
}

void prefers_the_ready_device() {
    auto picked = PickUsbDevice({{"A", "unauthorized"}, {"B", "device"}});
    CHECK(picked && picked->serial == "B");
    picked = PickUsbDevice({{"A", "unauthorized"}});
    CHECK(picked && picked->serial == "A" && picked->state == "unauthorized");
}

void run_process() {
    auto output = RunProcess(L"C:\\Windows\\System32\\cmd.exe", L"/c echo hola", 3000);
    CHECK(output && output->find("hola") != std::string::npos);

    const ULONGLONG start = GetTickCount64();
    CHECK(!RunProcess(L"C:\\Windows\\System32\\PING.EXE", L"-n 10 127.0.0.1", 500).has_value());
    CHECK(GetTickCount64() - start < 3000);

    CHECK(!RunProcess(L"C:\\no\\existe.exe", L"", 500).has_value());

    // Un proceso que deja un hijo vivo (como el demonio de adb) no bloquea la lectura.
    const ULONGLONG child = GetTickCount64();
    output = RunProcess(L"C:\\Windows\\System32\\cmd.exe",
                        L"/c echo listo & start /b C:\\Windows\\System32\\PING.EXE -n 4 127.0.0.1",
                        8000);
    CHECK(output && output->find("listo") != std::string::npos);
    CHECK(GetTickCount64() - child < 2000);
}

}  // namespace

int main() {
    parse_devices();
    only_usb();
    prefers_the_ready_device();
    run_process();
    return check_result();
}
