// Fuente multimedia de la camara virtual.
#pragma once
#include <windows.h>
#include <unknwn.h>

#include <mfidl.h>
#include <winrt/base.h>

#include <string>

namespace wcu {

// {8F3B6C21-5D4A-4E7F-9B1A-2C6D7E8F9A10}
inline constexpr GUID kCameraClsid = {
    0x8f3b6c21, 0x5d4a, 0x4e7f, {0x9b, 0x1a, 0x2c, 0x6d, 0x7e, 0x8f, 0x9a, 0x10}};

// Objeto que Windows crea al registrar la camara. Devuelve null si algo falla.
winrt::com_ptr<IMFActivate> CreateActivator(const std::wstring& busPath);

}  // namespace wcu
