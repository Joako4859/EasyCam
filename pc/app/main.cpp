#include <winsock2.h>
#include <windows.h>

#include <mfapi.h>

#include <atomic>
#include <cstdio>
#include <cwchar>
#include <filesystem>
#include <thread>
#include <vector>

#include "app/performance.h"
#include "app/vcam_host.h"
#include "app/window.h"
#include "common/framebus.h"
#include "common/image.h"

using namespace wcu;
namespace fs = std::filesystem;

namespace {

std::atomic<bool> g_quit{false};

BOOL WINAPI OnConsoleEvent(DWORD) {
    g_quit = true;
    return TRUE;
}

void Say(const wchar_t* text) {
    DWORD written = 0;
    WriteConsoleW(GetStdHandle(STD_OUTPUT_HANDLE), text, DWORD(wcslen(text)), &written, nullptr);
}

// Barras en movimiento a 30 fps hasta pulsar Enter o cerrar la consola.
int RunTestPattern() {
    AllocConsole();
    SetConsoleCtrlHandler(OnConsoleEvent, TRUE);
    auto writer = FrameBusWriter::Create(DefaultBusPath(), {1920, 1080, 30});
    VirtualCameraHost camera;
    if (!writer) {
        Say(L"No se pudo preparar el video. Ejecuta el instalador.\n");
    } else if (!camera.Start()) {
        Say(camera.LastError().c_str());
        Say(L"\n");
        writer.reset();
    } else {
        Say(L"Cámara \"Webcam USB\" encendida con imagen de prueba.\nPulsa Enter para apagarla.\n");
    }
    std::thread input([] {
        wchar_t line[8];
        DWORD read = 0;
        ReadConsoleW(GetStdHandle(STD_INPUT_HANDLE), line, 8, &read, nullptr);
        g_quit = true;
    });
    input.detach();

    Nv12Frame frame;
    for (uint32_t index = 0; !g_quit; ++index) {
        if (writer) {
            RenderTestPattern(1920, 1080, index, frame);
            writer->Write(frame.View(), GetTickCount64());
        }
        Sleep(33);
    }
    camera.Stop();
    return writer ? 0 : 1;
}

fs::path FindAdb() {
    wchar_t self[MAX_PATH]{};
    GetModuleFileNameW(nullptr, self, MAX_PATH);
    std::vector<fs::path> candidates{fs::path(self).parent_path() / L"adb.exe"};
    wchar_t sdk[MAX_PATH]{};
    if (GetEnvironmentVariableW(L"ANDROID_HOME", sdk, MAX_PATH))
        candidates.push_back(fs::path(sdk) / L"platform-tools" / L"adb.exe");
    candidates.push_back(L"E:\\dev-tools\\android-sdk\\platform-tools\\adb.exe");
    for (const fs::path& path : candidates)
        if (fs::exists(path)) return path;
    return {};
}

// Solo un programa puede escribir el video a la vez.
bool AlreadyRunning() {
    CreateMutexW(nullptr, TRUE, L"Local\\WebcamUsbApp");  // se libera al salir
    if (GetLastError() != ERROR_ALREADY_EXISTS) return false;
    if (HWND other = FindWindowW(kWindowClass, nullptr)) {
        ShowWindow(other, SW_RESTORE);
        SetForegroundWindow(other);
    }
    return true;
}

}  // namespace

int wmain(int argc, wchar_t** argv) {
    if (AlreadyRunning()) return 0;
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_SYSTEM_AWARE);
    if (FAILED(CoInitializeEx(nullptr, COINIT_MULTITHREADED))) return 1;
    if (FAILED(MFStartup(MF_VERSION))) return 1;
    // Sin esto, con la ventana en segundo plano el video cae a la mitad de los fps.
    KeepRealtimePerformance();
    const bool testPattern = argc == 2 && std::wcscmp(argv[1], L"--test-pattern") == 0;
    const int result = testPattern ? RunTestPattern() : RunWindow(FindAdb());
    MFShutdown();
    CoUninitialize();
    return result;
}
