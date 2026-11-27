// Carga la DLL compilada como lo haria Windows, sin registrarla.
#include <windows.h>
#include <unknwn.h>

#include <mfapi.h>
#include <mfidl.h>
#include <winrt/base.h>

#include "check.h"
#include "common/image.h"
#include "vcam/source.h"

using namespace wcu;

namespace {

void class_factory() {
    HMODULE module = LoadLibraryW(WCU_VCAM_DLL);
    CHECK(module != nullptr);
    if (!module) return;
    using GetClassObject = HRESULT(__stdcall*)(REFCLSID, REFIID, void**);
    auto get = reinterpret_cast<GetClassObject>(GetProcAddress(module, "DllGetClassObject"));
    CHECK(get != nullptr);
    CHECK(GetProcAddress(module, "DllCanUnloadNow") != nullptr);
    CHECK(GetProcAddress(module, "DllRegisterServer") != nullptr);
    CHECK(GetProcAddress(module, "DllUnregisterServer") != nullptr);
    if (!get) return;

    winrt::com_ptr<IClassFactory> factory;
    GUID other{1, 2, 3, {4}};
    CHECK(get(other, __uuidof(IClassFactory), factory.put_void()) == CLASS_E_CLASSNOTAVAILABLE);
    CHECK(SUCCEEDED(get(kCameraClsid, __uuidof(IClassFactory), factory.put_void())));
    if (!factory) return;
    winrt::com_ptr<IMFActivate> activator;
    CHECK(SUCCEEDED(factory->CreateInstance(nullptr, __uuidof(IMFActivate), activator.put_void())));
    CHECK(activator != nullptr);
    if (!activator) return;
    winrt::com_ptr<IMFMediaSource> source;
    CHECK(SUCCEEDED(activator->ActivateObject(__uuidof(IMFMediaSource), source.put_void())));
    if (source) source->Shutdown();
    activator->DetachObject();
}

void test_pattern() {
    Nv12Frame first, later;
    RenderTestPattern(640, 480, 0, first);
    RenderTestPattern(640, 480, 15, later);
    CHECK(first.width == 640 && first.height == 480 && first.data.size() == 460800);
    CHECK(first.data != later.data);  // las barras se mueven
    CHECK(first.data[0] != first.data[320]);  // hay barras distintas
}

}  // namespace

int main() {
    CHECK(SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED)));
    CHECK(SUCCEEDED(MFStartup(MF_VERSION)));
    class_factory();
    test_pattern();
    MFShutdown();
    CoUninitialize();
    return check_result();
}
