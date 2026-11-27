#include <winsock2.h>
#include <windows.h>

#include <fcntl.h>
#include <io.h>
#include <mfapi.h>

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cwchar>
#include <filesystem>
#include <memory>
#include <string>
#include <thread>

#include "app/adb.h"
#include "app/performance.h"
#include "app/pipeline.h"
#include "app/session.h"
#include "app/vcam_host.h"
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

// Sale al pulsar Enter o cerrar la ventana.
void WatchForQuit() {
    SetConsoleCtrlHandler(OnConsoleEvent, TRUE);
    std::thread input([] {
        std::getwchar();
        g_quit = true;
    });
    input.detach();
}

bool StartCamera(VirtualCameraHost& camera) {
    if (camera.Start()) return true;
    std::fwprintf(stderr, L"%ls\n", camera.LastError().c_str());
    return false;
}

std::optional<FrameBusWriter> CreateBus() {
    auto writer = FrameBusWriter::Create(DefaultBusPath(), {1920, 1080, 30});
    if (!writer)
        std::fwprintf(stderr, L"No se pudo crear %ls. Ejecuta el instalador.\n",
                      DefaultBusPath().c_str());
    return writer;
}

// Barras en movimiento a 30 fps hasta pulsar Enter o cerrar la ventana.
int RunTestPattern() {
    auto writer = CreateBus();
    VirtualCameraHost camera;
    if (!writer || !StartCamera(camera)) return 1;
    std::wprintf(L"Cámara \"Webcam USB\" encendida con imagen de prueba.\n"
                 L"Pulsa Enter para apagarla.\n");
    WatchForQuit();

    Nv12Frame frame;
    for (uint32_t index = 0; !g_quit; ++index) {
        RenderTestPattern(1920, 1080, index, frame);
        writer->Write(frame.View(), GetTickCount64());
        Sleep(33);
    }
    camera.Stop();
    return 0;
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

std::wstring Wide(const std::string& text) {
    const int length =
        MultiByteToWideChar(CP_UTF8, 0, text.data(), int(text.size()), nullptr, 0);
    std::wstring wide(size_t(length), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.data(), int(text.size()), wide.data(), length);
    return wide;
}

const wchar_t* Describe(LinkState state) {
    switch (state) {
        case LinkState::NoDevice:
            return L"Conecta el celular por USB con la depuración USB activada.";
        case LinkState::Unauthorized: return L"Autoriza esta PC en la pantalla del celular.";
        case LinkState::AppNotRunning:
            return L"Abre Webcam USB en el celular y toca Iniciar.";
        case LinkState::VersionMismatch:
            return L"El programa y la app son de versiones distintas. Actualiza ambos.";
        case LinkState::Connected: return L"Celular conectado.";
    }
    return L"";
}

// Video del celular con la camara frontal a 1080p30.
int RunStream() {
    const fs::path adb = FindAdb();
    if (adb.empty()) {
        std::fwprintf(stderr, L"No se encuentra adb.exe.\n");
        return 1;
    }
    auto writer = CreateBus();
    VirtualCameraHost camera;
    if (!writer || !StartCamera(camera)) return 1;

    std::unique_ptr<Session> session;
    std::atomic<bool> connected{false};
    Pipeline pipeline(*writer, [&session] {
        if (session) session->RequestKeyframe();
    });

    bool requested = false;
    SessionEvents events;
    events.onState = [&](LinkState state) {
        connected = state == LinkState::Connected;
        std::wprintf(L"%ls\n", Describe(state));
    };
    events.onCaps = [&](const Caps& caps) {
        if (requested) return;  // la sesion repite el pedido al reconectar
        for (const CameraInfo& info : caps.cameras) {
            if (info.facing != 0) continue;
            requested = true;
            session->SendStart({info.id, 1920, 1080, 30, 16'000'000});
            return;
        }
        std::wprintf(L"El celular no informa de una cámara frontal.\n");
    };
    events.onConfig = [&](const VideoConfig& config) {
        std::wprintf(L"Video: %ux%u a %u fps\n", config.width, config.height, config.fps);
        pipeline.OnConfig(config);
    };
    events.onFrame = [&](VideoFrame frame) { pipeline.OnFrame(std::move(frame)); };
    events.onStatus = [](const Status& status) {
        std::wprintf(L"Celular: %ls\n", Wide(status.text).c_str());
    };
    session = std::make_unique<Session>(MakeAdbTransportFactory(adb), std::move(events));

    std::wprintf(L"Cámara \"Webcam USB\" encendida. Pulsa Enter para salir.\n");
    WatchForQuit();
    session->Start();
    for (int tick = 1; !g_quit; ++tick) {
        Sleep(200);
        if (tick % 25 == 0) {
            const Stats stats = pipeline.TakeStats();
            if (connected)
                std::wprintf(L"  %.0f fps, %.1f Mbps, descartados: %llu\n", stats.fps,
                             stats.mbps, stats.dropped);
        }
    }
    session->Stop();  // deja de entregar video antes de destruir la tuberia
    camera.Stop();
    return 0;
}

}  // namespace

int wmain(int argc, wchar_t** argv) {
    _setmode(_fileno(stdout), _O_U16TEXT);
    _setmode(_fileno(stderr), _O_U16TEXT);
    if (FAILED(CoInitializeEx(nullptr, COINIT_MULTITHREADED))) return 1;
    if (FAILED(MFStartup(MF_VERSION))) return 1;
    // Sin esto, con la ventana en segundo plano el video cae a la mitad de los fps.
    KeepRealtimePerformance();
    int result = 2;
    if (argc == 2 && std::wcscmp(argv[1], L"--test-pattern") == 0)
        result = RunTestPattern();
    else if (argc == 2 && std::wcscmp(argv[1], L"--stream") == 0)
        result = RunStream();
    else
        std::wprintf(L"Uso: webcam-usb.exe --stream | --test-pattern\n");
    MFShutdown();
    CoUninitialize();
    return result;
}
