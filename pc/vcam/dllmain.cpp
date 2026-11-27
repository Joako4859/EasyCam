// Entradas COM de la DLL. Registro en HKLM porque la cargan los servicios de
// camara de Windows. Estructura portada de VCamSample (ver NOTICE).
#include <windows.h>
#include <unknwn.h>

#include <olectl.h>

#include <mfidl.h>
#include <winrt/base.h>

#include <string>

#include "common/framebus.h"
#include "vcam/source.h"

namespace {

HMODULE g_module = nullptr;

std::wstring ClsidKey() {
    wchar_t text[40]{};
    StringFromGUID2(wcu::kCameraClsid, text, 40);
    return std::wstring(L"Software\\Classes\\CLSID\\") + text;
}

LSTATUS SetValue(HKEY key, const wchar_t* name, const std::wstring& value) {
    return RegSetValueExW(key, name, 0, REG_SZ, reinterpret_cast<const BYTE*>(value.c_str()),
                          DWORD((value.size() + 1) * sizeof(wchar_t)));
}

struct ClassFactory : winrt::implements<ClassFactory, IClassFactory> {
    STDMETHODIMP CreateInstance(IUnknown* outer, REFIID riid, void** result) noexcept override {
        if (!result) return E_POINTER;
        *result = nullptr;
        if (outer) return CLASS_E_NOAGGREGATION;
        try {
            auto activator = wcu::CreateActivator(wcu::DefaultBusPath());
            return activator ? activator->QueryInterface(riid, result) : E_FAIL;
        } catch (...) {
            return winrt::to_hresult();
        }
    }
    STDMETHODIMP LockServer(BOOL) noexcept override { return S_OK; }
};

}  // namespace

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        g_module = module;
        DisableThreadLibraryCalls(module);
    }
    return TRUE;
}

STDAPI DllCanUnloadNow() { return winrt::get_module_lock() ? S_FALSE : S_OK; }

STDAPI DllGetClassObject(REFCLSID clsid, REFIID riid, LPVOID* result) {
    if (!result) return E_POINTER;
    *result = nullptr;
    if (clsid != wcu::kCameraClsid) return CLASS_E_CLASSNOTAVAILABLE;
    try {
        return winrt::make<ClassFactory>()->QueryInterface(riid, result);
    } catch (...) {
        return winrt::to_hresult();
    }
}

STDAPI DllRegisterServer() {
    wchar_t path[MAX_PATH]{};
    const DWORD length = GetModuleFileNameW(g_module, path, MAX_PATH);
    if (length == 0 || length == MAX_PATH) return SELFREG_E_CLASS;

    HKEY key = nullptr;
    const std::wstring name = ClsidKey() + L"\\InprocServer32";
    if (RegCreateKeyExW(HKEY_LOCAL_MACHINE, name.c_str(), 0, nullptr, 0, KEY_WRITE, nullptr, &key,
                        nullptr) != ERROR_SUCCESS)
        return SELFREG_E_CLASS;
    const bool written = SetValue(key, nullptr, path) == ERROR_SUCCESS &&
                         SetValue(key, L"ThreadingModel", L"Both") == ERROR_SUCCESS;
    RegCloseKey(key);
    return written ? S_OK : SELFREG_E_CLASS;
}

STDAPI DllUnregisterServer() {
    const LSTATUS status = RegDeleteTreeW(HKEY_LOCAL_MACHINE, ClsidKey().c_str());
    return status == ERROR_SUCCESS || status == ERROR_FILE_NOT_FOUND ? S_OK : SELFREG_E_CLASS;
}
