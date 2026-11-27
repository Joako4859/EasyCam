#include "app/vcam_host.h"

#include <mfapi.h>

#include <format>

#include "vcam/source.h"

namespace wcu {
namespace {

std::wstring ClsidText() {
    wchar_t text[40]{};
    StringFromGUID2(kCameraClsid, text, 40);
    return text;
}

bool IsRegistered() {
    const std::wstring key = L"Software\\Classes\\CLSID\\" + ClsidText() + L"\\InprocServer32";
    return RegGetValueW(HKEY_LOCAL_MACHINE, key.c_str(), nullptr, RRF_RT_REG_SZ, nullptr, nullptr,
                        nullptr) == ERROR_SUCCESS;
}

std::wstring Describe(const wchar_t* step, HRESULT hr) {
    std::wstring text = std::format(L"No se pudo {} la cámara (0x{:08X}).", step, uint32_t(hr));
    if (hr == E_ACCESSDENIED)
        text += L" Revisa en Configuración > Privacidad > Cámara que las aplicaciones tengan"
                L" acceso, y vuelve a ejecutar el instalador.";
    return text;
}

}  // namespace

bool VirtualCameraHost::Start() {
    if (camera_) return true;
    error_.clear();
    if (!IsRegistered()) {
        error_ = L"La cámara no está instalada. Ejecuta installer\\install.ps1 como administrador.";
        return false;
    }
    if (!mediaFoundation_) {
        const HRESULT hr = MFStartup(MF_VERSION);
        if (FAILED(hr)) {
            error_ = Describe(L"preparar", hr);
            return false;
        }
        mediaFoundation_ = true;
    }
    winrt::com_ptr<IMFVirtualCamera> camera;
    HRESULT hr = MFCreateVirtualCamera(
        MFVirtualCameraType_SoftwareCameraSource, MFVirtualCameraLifetime_Session,
        MFVirtualCameraAccess_CurrentUser, L"Webcam USB", ClsidText().c_str(), nullptr, 0,
        camera.put());
    if (FAILED(hr)) {
        error_ = Describe(L"crear", hr);
        return false;
    }
    hr = camera->Start(nullptr);
    if (FAILED(hr)) {
        camera->Remove();
        error_ = Describe(L"encender", hr);
        return false;
    }
    camera_ = std::move(camera);
    return true;
}

void VirtualCameraHost::Stop() {
    if (camera_) {
        // Sin Shutdown: provoca un segundo cierre de la fuente e impide quitarla.
        camera_->Remove();
        camera_ = nullptr;
    }
    if (mediaFoundation_) {
        MFShutdown();
        mediaFoundation_ = false;
    }
}

}  // namespace wcu
