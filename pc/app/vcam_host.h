// Enciende la camara virtual mientras el programa esta abierto.
#pragma once
#include <windows.h>
#include <unknwn.h>

#include <mfidl.h>
#include <mfvirtualcamera.h>
#include <winrt/base.h>

#include <string>

namespace wcu {

class VirtualCameraHost {
public:
    ~VirtualCameraHost() { Stop(); }

    // Requiere COM inicializado. El bus de fotogramas debe existir antes.
    bool Start();
    void Stop();
    std::wstring LastError() const { return error_; }

private:
    winrt::com_ptr<IMFVirtualCamera> camera_;
    std::wstring error_;
    bool mediaFoundation_ = false;
};

}  // namespace wcu
