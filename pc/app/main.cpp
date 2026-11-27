#include <fcntl.h>
#include <io.h>

#include <atomic>
#include <cstdio>
#include <cwchar>
#include <thread>

#include "app/vcam_host.h"
#include "common/framebus.h"
#include "common/image.h"

using namespace wcu;

namespace {

std::atomic<bool> g_quit{false};

BOOL WINAPI OnConsoleEvent(DWORD) {
    g_quit = true;
    return TRUE;
}

// Barras en movimiento a 30 fps hasta pulsar Enter o cerrar la ventana.
int RunTestPattern() {
    auto writer = FrameBusWriter::Create(DefaultBusPath(), {1920, 1080, 30});
    if (!writer) {
        std::fwprintf(stderr, L"No se pudo crear %ls. Ejecuta el instalador.\n",
                      DefaultBusPath().c_str());
        return 1;
    }
    VirtualCameraHost camera;
    if (!camera.Start()) {
        std::fwprintf(stderr, L"%ls\n", camera.LastError().c_str());
        return 1;
    }
    std::wprintf(L"Cámara \"Webcam USB\" encendida con imagen de prueba.\n"
                 L"Pulsa Enter para apagarla.\n");

    SetConsoleCtrlHandler(OnConsoleEvent, TRUE);
    std::thread input([] {
        std::getwchar();
        g_quit = true;
    });
    input.detach();

    Nv12Frame frame;
    for (uint32_t index = 0; !g_quit; ++index) {
        RenderTestPattern(1920, 1080, index, frame);
        writer->Write(frame.View(), GetTickCount64());
        Sleep(33);
    }
    camera.Stop();
    return 0;
}

}  // namespace

int wmain(int argc, wchar_t** argv) {
    _setmode(_fileno(stdout), _O_U16TEXT);
    _setmode(_fileno(stderr), _O_U16TEXT);
    if (FAILED(CoInitializeEx(nullptr, COINIT_MULTITHREADED))) return 1;
    int result = 2;
    if (argc == 2 && std::wcscmp(argv[1], L"--test-pattern") == 0)
        result = RunTestPattern();
    else
        std::wprintf(L"Uso: webcam-usb.exe --test-pattern\n");
    CoUninitialize();
    return result;
}
