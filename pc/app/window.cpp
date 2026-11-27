#include <winsock2.h>
#include <windows.h>

#include <commctrl.h>

#include "app/window.h"

#include <atomic>
#include <cmath>
#include <deque>
#include <format>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "app/adb.h"
#include "app/controller.h"
#include "app/pipeline.h"
#include "app/session.h"
#include "app/vcam_host.h"
#include "common/framebus.h"
#include "common/image.h"

#pragma comment(linker, \
    "\"/manifestdependency:type='win32' name='Microsoft.Windows.Common-Controls' " \
    "version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")

namespace wcu {
namespace {

constexpr UINT kRunTasks = WM_APP + 1;
constexpr UINT kPreviewReady = WM_APP + 2;
constexpr UINT_PTR kTick = 1;
constexpr uint32_t kPreviewW = 640, kPreviewH = 360;

// Medidas a 96 ppp.
constexpr int kMargin = 16, kPanelX = kMargin + 640 + kMargin, kLabelW = 130, kInputW = 200,
              kRow = 36, kLine = 22;
constexpr int kClientW = kPanelX + kLabelW + kInputW + kMargin;
constexpr int kClientH = kMargin + 360 + 8 + 4 * kLine + kMargin;

enum Id : int {
    kCamera = 100, kSize, kFps, kQuality, kRotation, kMirror, kZoom, kExposure, kFocus, kTorch,
};

std::wstring Wide(const std::string& text) {
    const int length = MultiByteToWideChar(CP_UTF8, 0, text.data(), int(text.size()), nullptr, 0);
    std::wstring wide(size_t(length), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.data(), int(text.size()), wide.data(), length);
    return wide;
}

const wchar_t* Describe(LinkState state) {
    switch (state) {
        case LinkState::NoDevice:
            return L"Conecta el celular por USB con la depuración USB activada.";
        case LinkState::Unauthorized: return L"Autoriza esta PC en la pantalla del celular.";
        case LinkState::AppNotRunning: return L"Abre Webcam USB en el celular y toca Iniciar.";
        case LinkState::VersionMismatch:
            return L"El programa y la app son de versiones distintas. Actualiza ambos.";
        case LinkState::Connected: return L"Celular conectado.";
    }
    return L"";
}

std::wstring CameraName(const CameraInfo& camera) {
    const wchar_t* side = camera.facing == 0 ? L"Frontal"
                          : camera.facing == 1 ? L"Trasera"
                                               : L"Externa";
    return std::format(L"{} ({})", side, Wide(camera.id));
}

class MainWindow {
public:
    explicit MainWindow(std::filesystem::path adb)
        : adb_(std::move(adb)),
          settingsPath_(DefaultSettingsPath()),
          controller_(LoadSettings(settingsPath_)) {}

    int Run();

private:
    static LRESULT CALLBACK Procedure(HWND window, UINT message, WPARAM wParam, LPARAM lParam);
    LRESULT Handle(UINT message, WPARAM wParam, LPARAM lParam);

    int Scale(int value) const { return MulDiv(value, dpi_, 96); }
    HWND Create(const wchar_t* type, const wchar_t* text, DWORD style, int x, int y, int w, int h,
                int id = 0);
    void CreateControls();
    void StartVideo();
    void Shutdown();

    void Post(std::function<void()> task);
    void RunTasks();
    void OnPreview(const Nv12Frame& frame);
    void ShowPreview(const Nv12Frame& frame);
    void Paint();

    void Refresh();
    void RefreshLabels();
    void Apply(const std::optional<StartRequest>& request);
    void SendControls(const Controls& controls);
    void Save() { SaveSettings(settingsPath_, controller_.settings()); }
    void OnCommand(int id, int code);
    void OnSlider(HWND slider, int code);
    void OnTick();

    static void Fill(HWND combo, const std::vector<std::wstring>& items, int selected) {
        SendMessageW(combo, CB_RESETCONTENT, 0, 0);
        for (const std::wstring& item : items)
            SendMessageW(combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(item.c_str()));
        SendMessageW(combo, CB_SETCURSEL, WPARAM(selected), 0);
    }
    static void SetRange(HWND slider, int min, int max, int position) {
        SendMessageW(slider, TBM_SETRANGEMIN, FALSE, min);
        SendMessageW(slider, TBM_SETRANGEMAX, FALSE, max);
        SendMessageW(slider, TBM_SETPOS, TRUE, position);
    }
    static int Position(HWND slider) { return int(SendMessageW(slider, TBM_GETPOS, 0, 0)); }
    static bool Checked(HWND box) { return SendMessageW(box, BM_GETCHECK, 0, 0) == BST_CHECKED; }

    const std::filesystem::path adb_;
    const std::filesystem::path settingsPath_;
    Controller controller_;

    HWND window_ = nullptr;
    int dpi_ = 96;
    HFONT font_ = nullptr;
    HWND camera_ = nullptr, size_ = nullptr, fps_ = nullptr, rotation_ = nullptr;
    HWND quality_ = nullptr, zoom_ = nullptr, exposure_ = nullptr;
    HWND mirror_ = nullptr, focus_ = nullptr, torch_ = nullptr;
    HWND qualityLabel_ = nullptr, zoomLabel_ = nullptr, exposureLabel_ = nullptr;
    HWND state_ = nullptr, detail_ = nullptr, stats_ = nullptr, notice_ = nullptr;

    std::optional<FrameBusWriter> bus_;
    VirtualCameraHost virtualCamera_;
    std::unique_ptr<Session> session_;
    std::unique_ptr<Pipeline> pipeline_;
    std::atomic<bool> connected_{false};

    std::mutex tasksMutex_;
    std::deque<std::function<void()>> tasks_;

    std::mutex previewMutex_;
    std::vector<uint32_t> preview_;
    Nv12Frame previewScaled_;  // solo se usa con el candado
    std::atomic<ULONGLONG> lastPreview_{0};
    std::atomic<bool> previewPending_{false};
    std::atomic<bool> visible_{true};
};

HWND MainWindow::Create(const wchar_t* type, const wchar_t* text, DWORD style, int x, int y,
                        int w, int h, int id) {
    HWND control = CreateWindowExW(0, type, text, WS_CHILD | WS_VISIBLE | style, Scale(x),
                                   Scale(y), Scale(w), Scale(h), window_,
                                   reinterpret_cast<HMENU>(INT_PTR(id)),
                                   GetModuleHandleW(nullptr), nullptr);
    SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(font_), TRUE);
    return control;
}

void MainWindow::CreateControls() {
    NONCLIENTMETRICSW metrics{};
    metrics.cbSize = sizeof(metrics);
    SystemParametersInfoForDpi(SPI_GETNONCLIENTMETRICS, sizeof(metrics), &metrics, 0, UINT(dpi_));
    font_ = CreateFontIndirectW(&metrics.lfMessageFont);

    int y = kMargin;
    auto label = [&](const wchar_t* text) {
        return Create(L"STATIC", text, SS_LEFT, kPanelX, y + 4, kLabelW, kLine);
    };
    auto combo = [&](const wchar_t* text, int id) {
        label(text);
        HWND box = Create(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_TABSTOP | WS_VSCROLL,
                          kPanelX + kLabelW, y, kInputW, 240, id);
        y += kRow;
        return box;
    };
    auto slider = [&](const wchar_t* text, int id, HWND& caption) {
        caption = label(text);
        HWND bar = Create(TRACKBAR_CLASSW, L"", TBS_HORZ | TBS_NOTICKS | WS_TABSTOP,
                          kPanelX + kLabelW, y, kInputW, 28, id);
        y += kRow;
        return bar;
    };
    auto check = [&](const wchar_t* text, int id) {
        HWND box = Create(L"BUTTON", text, BS_AUTOCHECKBOX | WS_TABSTOP, kPanelX + kLabelW, y + 2,
                          kInputW, kLine, id);
        y += kRow;
        return box;
    };

    camera_ = combo(L"Cámara", kCamera);
    size_ = combo(L"Resolución", kSize);
    fps_ = combo(L"Fotogramas/s", kFps);
    quality_ = slider(L"Calidad", kQuality, qualityLabel_);
    rotation_ = combo(L"Rotar", kRotation);
    mirror_ = check(L"Espejo", kMirror);
    zoom_ = slider(L"Zoom", kZoom, zoomLabel_);
    exposure_ = slider(L"Exposición", kExposure, exposureLabel_);
    focus_ = check(L"Enfoque fijo", kFocus);
    torch_ = check(L"Linterna", kTorch);

    int line = kMargin + 360 + 8;
    auto status = [&] {
        HWND text = Create(L"STATIC", L"", SS_LEFT | SS_ENDELLIPSIS, kMargin, line, 640, kLine);
        line += kLine;
        return text;
    };
    state_ = status();
    detail_ = status();
    stats_ = status();
    notice_ = status();

    Fill(rotation_, {L"0°", L"90°", L"180°", L"270°"},
         int(controller_.settings().rotation));
    SendMessageW(mirror_, BM_SETCHECK,
                 controller_.settings().mirror ? BST_CHECKED : BST_UNCHECKED, 0);
}

// Pone los controles de acuerdo con lo elegido y con lo que admite la camara.
void MainWindow::Refresh() {
    const Settings& s = controller_.settings();
    const CameraInfo* camera = controller_.Camera();

    std::vector<std::wstring> items;
    int selected = -1;
    for (const CameraInfo& info : controller_.caps().cameras) {
        if (info.modes.empty()) continue;
        if (info.id == s.cameraId) selected = int(items.size());
        items.push_back(CameraName(info));
    }
    Fill(camera_, items, selected);

    items.clear();
    selected = -1;
    for (const auto& [width, height] : controller_.Sizes()) {
        if (width == s.width && height == s.height) selected = int(items.size());
        items.push_back(std::format(L"{}×{}", width, height));
    }
    Fill(size_, items, selected);

    items.clear();
    selected = -1;
    for (uint8_t rate : controller_.Rates()) {
        if (rate == s.fps) selected = int(items.size());
        items.push_back(std::to_wstring(rate));
    }
    Fill(fps_, items, selected);

    const Controls controls = controller_.CurrentControls();
    SetRange(quality_, int(kMinBitrate / 1'000'000), int(kMaxBitrate / 1'000'000),
             int(s.bitrate / 1'000'000));
    if (camera) {
        SetRange(zoom_, int(std::lround(camera->zoomMin * 10)),
                 int(std::lround(camera->zoomMax * 10)), int(std::lround(controls.zoom * 10)));
        SetRange(exposure_, camera->evMin, camera->evMax, controls.ev);
    }
    SendMessageW(focus_, BM_SETCHECK, controls.focusLocked ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(torch_, BM_SETCHECK, controls.torch ? BST_CHECKED : BST_UNCHECKED, 0);

    const bool ready = camera != nullptr;
    for (HWND control : {camera_, size_, fps_, quality_}) EnableWindow(control, ready);
    EnableWindow(zoom_, ready && camera->zoomMax > camera->zoomMin);
    EnableWindow(exposure_, ready && camera->evMax > camera->evMin);
    EnableWindow(focus_, ready && camera->focusLock);
    EnableWindow(torch_, ready && camera->torch);
    if (controller_.NeedsRestart())
        SetWindowTextW(notice_,
                       L"Reinicia el programa para ofrecer más calidad en la cámara.");
    RefreshLabels();
}

void MainWindow::RefreshLabels() {
    SetWindowTextW(qualityLabel_,
                   std::format(L"Calidad: {} Mbps", Position(quality_)).c_str());
    const CameraInfo* camera = controller_.Camera();
    const Controls controls = controller_.CurrentControls();
    SetWindowTextW(zoomLabel_, camera ? std::format(L"Zoom: {:.1f}×", controls.zoom).c_str()
                                      : L"Zoom");
    SetWindowTextW(exposureLabel_,
                   camera ? std::format(L"Exposición: {:+.1f}", controls.ev * camera->evStep).c_str()
                          : L"Exposición");
}

void MainWindow::Apply(const std::optional<StartRequest>& request) {
    if (request && session_) {
        session_->SendControls(controller_.CurrentControls());
        session_->SendStart(*request);
    }
    Save();
    Refresh();
}

void MainWindow::SendControls(const Controls& controls) {
    if (session_) session_->SendControls(controls);
    Save();
    RefreshLabels();
}

void MainWindow::OnCommand(int id, int code) {
    const bool chose = code == CBN_SELCHANGE;
    auto index = [](HWND combo) { return int(SendMessageW(combo, CB_GETCURSEL, 0, 0)); };
    switch (id) {
        case kCamera: {
            if (!chose) return;
            int wanted = index(camera_);
            for (const CameraInfo& info : controller_.caps().cameras) {
                if (info.modes.empty() || wanted-- != 0) continue;
                const std::string chosen = info.id;
                Apply(controller_.SelectCamera(chosen));
                return;
            }
            return;
        }
        case kSize: {
            const auto sizes = controller_.Sizes();
            const int i = index(size_);
            if (chose && i >= 0 && i < int(sizes.size()))
                Apply(controller_.SelectSize(sizes[i].first, sizes[i].second));
            return;
        }
        case kFps: {
            const auto rates = controller_.Rates();
            const int i = index(fps_);
            if (chose && i >= 0 && i < int(rates.size()))
                Apply(controller_.SelectFps(rates[i]));
            return;
        }
        case kRotation:
        case kMirror: {
            if (id == kRotation && !chose) return;
            controller_.SelectRotation(Rotation(index(rotation_)));
            controller_.SelectMirror(Checked(mirror_));
            if (pipeline_)
                pipeline_->SetTransform(controller_.settings().rotation,
                                        controller_.settings().mirror);
            Save();
            return;
        }
        case kFocus: SendControls(controller_.SetFocusLocked(Checked(focus_))); return;
        case kTorch: SendControls(controller_.SetTorch(Checked(torch_))); return;
        default: return;
    }
}

void MainWindow::OnSlider(HWND slider, int code) {
    if (slider == quality_) {
        // Cambiar la calidad reinicia la camara: solo al soltar el control.
        if (code == TB_ENDTRACK)
            Apply(controller_.SelectBitrate(uint32_t(Position(quality_)) * 1'000'000));
        else
            RefreshLabels();
    } else if (slider == zoom_) {
        const float zoom = Position(zoom_) / 10.0f;
        if (zoom != controller_.CurrentControls().zoom) SendControls(controller_.SetZoom(zoom));
    } else if (slider == exposure_) {
        const int ev = Position(exposure_);
        if (ev != controller_.CurrentControls().ev) SendControls(controller_.SetEv(ev));
    }
}

void MainWindow::Post(std::function<void()> task) {
    {
        std::lock_guard lock(tasksMutex_);
        tasks_.push_back(std::move(task));
    }
    PostMessageW(window_, kRunTasks, 0, 0);
}

void MainWindow::RunTasks() {
    std::deque<std::function<void()>> tasks;
    {
        std::lock_guard lock(tasksMutex_);
        tasks.swap(tasks_);
    }
    for (auto& task : tasks) task();
}

void MainWindow::ShowPreview(const Nv12Frame& frame) {
    {
        std::lock_guard lock(previewMutex_);
        FitInto(frame.View(), kPreviewW, kPreviewH, previewScaled_);
        ConvertToBgra(previewScaled_.View(), preview_);
    }
    if (!previewPending_.exchange(true)) PostMessageW(window_, kPreviewReady, 0, 0);
}

// Desde el hilo de decodificacion.
void MainWindow::OnPreview(const Nv12Frame& frame) {
    lastPreview_ = GetTickCount64();
    if (visible_) ShowPreview(frame);
}

void MainWindow::Paint() {
    PAINTSTRUCT paint;
    HDC dc = BeginPaint(window_, &paint);
    std::lock_guard lock(previewMutex_);
    if (preview_.size() == size_t(kPreviewW) * kPreviewH) {
        BITMAPINFO info{};
        info.bmiHeader.biSize = sizeof(info.bmiHeader);
        info.bmiHeader.biWidth = kPreviewW;
        info.bmiHeader.biHeight = -LONG(kPreviewH);  // de arriba abajo
        info.bmiHeader.biPlanes = 1;
        info.bmiHeader.biBitCount = 32;
        SetStretchBltMode(dc, HALFTONE);
        SetBrushOrgEx(dc, 0, 0, nullptr);
        StretchDIBits(dc, Scale(kMargin), Scale(kMargin), Scale(640), Scale(360), 0, 0, kPreviewW,
                      kPreviewH, preview_.data(), &info, DIB_RGB_COLORS, SRCCOPY);
    }
    EndPaint(window_, &paint);
}

void MainWindow::OnTick() {
    if (!pipeline_) return;
    const Stats stats = pipeline_->TakeStats();
    SetWindowTextW(stats_, connected_
                               ? std::format(L"{:.0f} fps · {:.1f} Mbps · descartados: {}",
                                             stats.fps, stats.mbps, stats.dropped)
                                     .c_str()
                               : L"");
    if (GetTickCount64() - lastPreview_ > 1500) {
        Nv12Frame placeholder;
        RenderPlaceholder(kPreviewW, kPreviewH, placeholder);
        ShowPreview(placeholder);
    }
}

void MainWindow::StartVideo() {
    bus_ = FrameBusWriter::Create(DefaultBusPath(), controller_.settings().limits);
    if (!bus_) {
        SetWindowTextW(state_, L"No se pudo preparar el video. Ejecuta el instalador.");
        return;
    }
    if (!virtualCamera_.Start())
        SetWindowTextW(notice_, virtualCamera_.LastError().c_str());

    pipeline_ = std::make_unique<Pipeline>(*bus_, [this] {
        if (session_) session_->RequestKeyframe();
    });
    pipeline_->SetTransform(controller_.settings().rotation, controller_.settings().mirror);
    pipeline_->SetPreview([this](const Nv12Frame& frame) { OnPreview(frame); });

    if (adb_.empty()) {
        SetWindowTextW(state_, L"No se encuentra adb.exe. Vuelve a instalar el programa.");
        return;
    }
    SessionEvents events;
    events.onState = [this](LinkState state) {
        connected_ = state == LinkState::Connected;
        Post([this, state] {
            SetWindowTextW(state_, Describe(state));
            if (state == LinkState::Connected) SetWindowTextW(detail_, L"");
        });
    };
    events.onCaps = [this](const Caps& caps) {
        Post([this, caps] { Apply(controller_.OnCaps(caps)); });
    };
    events.onConfig = [this](const VideoConfig& config) { pipeline_->OnConfig(config); };
    events.onFrame = [this](VideoFrame frame) { pipeline_->OnFrame(std::move(frame)); };
    events.onStatus = [this](const Status& status) {
        Post([this, text = status.text] {
            SetWindowTextW(detail_, (L"Celular: " + Wide(text)).c_str());
        });
    };
    session_ = std::make_unique<Session>(MakeAdbTransportFactory(adb_), std::move(events));
    session_->SendControls(controller_.CurrentControls());
    session_->Start();
}

void MainWindow::Shutdown() {
    if (session_) session_->Stop();  // deja de entregar video
    pipeline_.reset();
    session_.reset();
    virtualCamera_.Stop();
}

LRESULT MainWindow::Handle(UINT message, WPARAM wParam, LPARAM lParam) {
    switch (message) {
        case WM_COMMAND: OnCommand(LOWORD(wParam), HIWORD(wParam)); return 0;
        case WM_HSCROLL: OnSlider(reinterpret_cast<HWND>(lParam), LOWORD(wParam)); return 0;
        case WM_TIMER: OnTick(); return 0;
        case WM_SIZE: visible_ = wParam != SIZE_MINIMIZED; return 0;
        case WM_PAINT: Paint(); return 0;
        case WM_CTLCOLORSTATIC:
            SetBkMode(reinterpret_cast<HDC>(wParam), TRANSPARENT);
            return reinterpret_cast<LRESULT>(GetSysColorBrush(COLOR_BTNFACE));
        case kRunTasks: RunTasks(); return 0;
        case kPreviewReady: {
            previewPending_ = false;
            const RECT area{Scale(kMargin), Scale(kMargin), Scale(kMargin + 640),
                            Scale(kMargin + 360)};
            InvalidateRect(window_, &area, FALSE);
            return 0;
        }
        case WM_DESTROY:
            KillTimer(window_, kTick);
            Shutdown();
            Save();
            PostQuitMessage(0);
            return 0;
        default: return DefWindowProcW(window_, message, wParam, lParam);
    }
}

LRESULT CALLBACK MainWindow::Procedure(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    if (message == WM_NCCREATE) {
        auto* create = reinterpret_cast<CREATESTRUCTW*>(lParam);
        auto* self = static_cast<MainWindow*>(create->lpCreateParams);
        self->window_ = window;
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }
    auto* self = reinterpret_cast<MainWindow*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    return self ? self->Handle(message, wParam, lParam)
                : DefWindowProcW(window, message, wParam, lParam);
}

int MainWindow::Run() {
    INITCOMMONCONTROLSEX common{sizeof(common), ICC_BAR_CLASSES | ICC_STANDARD_CLASSES};
    InitCommonControlsEx(&common);

    WNDCLASSEXW type{};
    type.cbSize = sizeof(type);
    type.lpfnWndProc = Procedure;
    type.hInstance = GetModuleHandleW(nullptr);
    type.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    type.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
    type.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
    type.lpszClassName = kWindowClass;
    RegisterClassExW(&type);

    dpi_ = int(GetDpiForSystem());
    const DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN;
    RECT bounds{0, 0, Scale(kClientW), Scale(kClientH)};
    AdjustWindowRectExForDpi(&bounds, style, FALSE, 0, UINT(dpi_));
    CreateWindowExW(0, kWindowClass, L"Webcam USB", style, CW_USEDEFAULT, CW_USEDEFAULT,
                    bounds.right - bounds.left, bounds.bottom - bounds.top, nullptr, nullptr,
                    type.hInstance, this);
    if (!window_) return 1;

    CreateControls();
    Refresh();
    StartVideo();
    SetTimer(window_, kTick, 1000, nullptr);
    ShowWindow(window_, SW_SHOWNORMAL);

    MSG message;
    while (GetMessageW(&message, nullptr, 0, 0) > 0) {
        if (IsDialogMessageW(window_, &message)) continue;  // Tab entre controles
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    if (font_) DeleteObject(font_);
    return 0;
}

}  // namespace

int RunWindow(const std::filesystem::path& adb) { return MainWindow(adb).Run(); }

}  // namespace wcu
