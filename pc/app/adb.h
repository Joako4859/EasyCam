// Conexion con el celular a traves de adb, solo por USB.
#pragma once
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "app/session.h"

namespace wcu {

struct AdbDevice {
    std::string serial, state;
};

std::vector<AdbDevice> ParseDevices(std::string_view adbDevicesOutput);

// Descarta dispositivos por red y emuladores; prefiere uno listo.
std::optional<AdbDevice> PickUsbDevice(const std::vector<AdbDevice>& devices);

// Salida estandar del proceso, o vacio si no arranca o tarda mas de timeoutMs.
std::optional<std::string> RunProcess(const std::filesystem::path& exe, const std::wstring& arguments,
                                      uint32_t timeoutMs);

TransportFactory MakeAdbTransportFactory(std::filesystem::path adbExe);

}  // namespace wcu
