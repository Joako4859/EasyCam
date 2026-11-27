#include <winsock2.h>
#include <windows.h>

#include <dwmapi.h>
#include <windowsx.h>

#include "app/window.h"

#include <algorithm>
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
#include "app/renderer.h"
#include "app/session.h"
#include "app/ui_model.h"
#include "app/vcam_host.h"
#include "common/framebus.h"
#include "common/image.h"

namespace wcu {
namespace {

constexpr UINT kRunTasks = WM_APP + 1;
constexpr UINT kPreviewReady = WM_APP + 2;
constexpr UINT_PTR kTick = 1;
constexpr uint32_t kPreviewW = 960, kPreviewH = 540;
constexpr float kClientW = 960, kClientH = 600;  // unidades de 96 ppp
constexpr ULONGLONG kVideoRecentMs = 1500;

std::wstring Wide(const std::string& text) {
    const int length = MultiByteToWideChar(CP_UTF8, 0, text.data(), int(text.size()), nullptr, 0);
    std::wstring wide(size_t(length), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.data(), int(text.size()), wide.data(), length);
    return wide;
}

bool IsSlider(Element e) {
    return e == Element::Zoom || e == Element::Exposure || e == Element::Quality;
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

    void StartVideo();
    void Shutdown();
    void Post(std::function<void()> task);
    void RunTasks();
    void OnPreview(const Nv12Frame& frame);
    bool VideoRecent() const { return GetTickCount64() - lastPreview_ < kVideoRecentMs; }
    void OnTick();

    Layout CurrentLayout() const { return ComputeLayout(kClientW, kClientH, panelOpen_); }
    bool Enabled(Element element) const;
    UiState State() const;
    void Redraw() { InvalidateRect(window_, nullptr, FALSE); }
    void Paint();

    void Activate(Element element);
    void ChooseFromMenu(Element element);
    void Apply(const std::optional<StartRequest>& request);
    void SendControls(const Controls& controls);
    void ApplyTransform();
    void Save() { SaveSettings(settingsPath_, controller_.settings()); }

    // Controles deslizantes: zoom en decimas, calidad en Mbps.
    SliderView Slider(Element element) const;
    void SetSlider(Element element, int value);
    void CommitQuality();
    void DragTo(float x);
    void EndDrag();

    void OnMouseMove(float x, float y);
    void OnMouseDown(float x, float y);
    void OnMouseUp(float x, float y);
    void OnKeyDown(WPARAM key);
    float ToUnits(int pixels) const { return pixels * 96.0f / dpi_; }

    const std::filesystem::path adb_;
    const std::filesystem::path settingsPath_;
    Controller controller_;
    Renderer renderer_;

    HWND window_ = nullptr;
    float dpi_ = 96;

    bool panelOpen_ = false;
    Element focus_ = Element::None;
    Element hover_ = Element::None;
    Element pressed_ = Element::None;
    Element dragging_ = Element::None;
    bool focusVisible_ = false;
    bool trackingMouse_ = false;
    std::optional<int> pendingQuality_;  // se aplica al soltar

    LinkState link_ = LinkState::NoDevice;
    PhoneError phoneError_;
    std::wstring cameraError_;
    std::wstring stats_;

    std::optional<FrameBusWriter> bus_;
    VirtualCameraHost virtualCamera_;
    std::unique_ptr<Session> session_;
    std::unique_ptr<Pipeline> pipeline_;

    std::mutex tasksMutex_;
    std::deque<std::function<void()>> tasks_;

    std::mutex previewMutex_;
    std::vector<uint32_t> preview_;
    Nv12Frame previewScaled_;  // solo se usa con el candado
    std::atomic<ULONGLONG> lastPreview_{0};
    std::atomic<bool> previewPending_{false};
    std::atomic<bool> visible_{true};
    bool showingVideo_ = false;
};

bool MainWindow::Enabled(Element element) const {
    const CameraInfo* camera = controller_.Camera();
    switch (element) {
        case Element::Camera: return controller_.NextCamera().has_value();
        case Element::Rotate:
        case Element::Mirror:
        case Element::Settings: return true;
        case Element::Resolution: return controller_.Sizes().size() > 1;
        case Element::Fps: return controller_.Rates().size() > 1;
        case Element::Zoom: return camera && camera->zoomMax > camera->zoomMin;
        case Element::Exposure: return camera && camera->evMax > camera->evMin;
        case Element::Quality: return camera != nullptr;
        case Element::Focus: return camera && camera->focusLock;
        case Element::Torch: return camera && camera->torch;
        case Element::None: return false;
    }
    return false;
}

SliderView MainWindow::Slider(Element element) const {
    const CameraInfo* camera = controller_.Camera();
    const Controls controls = controller_.CurrentControls();
    SliderView view;
    if (element == Element::Zoom) {
        view.min = camera ? int(std::lround(camera->zoomMin * 10)) : 10;
        view.max = camera ? int(std::lround(camera->zoomMax * 10)) : 10;
        view.value = int(std::lround(controls.zoom * 10));
        view.text = std::format(L"{:.1f}×", controls.zoom);
    } else if (element == Element::Exposure) {
        view.min = camera ? camera->evMin : 0;
        view.max = camera ? camera->evMax : 0;
        view.value = controls.ev;
        view.text = std::format(L"{:+.1f}", camera ? controls.ev * camera->evStep : 0.0f);
    } else {
        view.min = int(kMinBitrate / 1'000'000);
        view.max = int(kMaxBitrate / 1'000'000);
        view.value = pendingQuality_.value_or(int(controller_.settings().bitrate / 1'000'000));
        view.text = std::format(L"{} Mbps", view.value);
    }
    return view;
}

UiState MainWindow::State() const {
    const Settings& s = controller_.settings();
    const Controls controls = controller_.CurrentControls();
    UiState state;
    state.panelOpen = panelOpen_;
    state.focus = focus_;
    state.hover = hover_;
    state.focusVisible = focusVisible_;
    state.status = DescribeView(
        {link_, VideoRecent(), phoneError_.Text(), cameraError_, controller_.NeedsRestart()});
    const bool ready = controller_.Camera() != nullptr;
    state.resolution = ready ? std::format(L"{}p", s.height) : L"—";
    state.fps = ready ? std::to_wstring(s.fps) : L"—";
    state.stats = stats_;
    state.zoom = Slider(Element::Zoom);
    state.exposure = Slider(Element::Exposure);
    state.quality = Slider(Element::Quality);
    state.mirror = s.mirror;
    state.focusLocked = controls.focusLocked;
    state.torch = controls.torch;
    state.enabled = [this](Element element) { return Enabled(element); };
    return state;
}

void MainWindow::Paint() {
    PAINTSTRUCT paint;
    BeginPaint(window_, &paint);
    {
        std::lock_guard lock(previewMutex_);
        showingVideo_ = VideoRecent() && preview_.size() == size_t(kPreviewW) * kPreviewH;
        if (showingVideo_)
            renderer_.SetPreview(preview_.data(), kPreviewW, kPreviewH);
        else
            renderer_.SetPreview(nullptr, 0, 0);
    }
    renderer_.Draw(CurrentLayout(), State());
    EndPaint(window_, &paint);
}

void MainWindow::Apply(const std::optional<StartRequest>& request) {
    if (request && session_) {
        session_->SendControls(controller_.CurrentControls());
        session_->SendStart(*request);
    }
    Save();
    Redraw();
}

void MainWindow::SendControls(const Controls& controls) {
    if (session_) session_->SendControls(controls);
    Save();
    Redraw();
}

void MainWindow::ApplyTransform() {
    if (pipeline_)
        pipeline_->SetTransform(controller_.settings().rotation, controller_.settings().mirror);
    Save();
    Redraw();
}

void MainWindow::ChooseFromMenu(Element element) {
    Box box{};
    for (const auto& [item, itemBox] : CurrentLayout().items)
        if (item == element) box = itemBox;

    const auto sizes = controller_.Sizes();
    const auto rates = controller_.Rates();
    const Settings& s = controller_.settings();
    HMENU menu = CreatePopupMenu();
    if (element == Element::Resolution) {
        for (size_t i = 0; i < sizes.size(); ++i) {
            const bool chosen = sizes[i].first == s.width && sizes[i].second == s.height;
            AppendMenuW(menu, MF_STRING | (chosen ? MF_CHECKED : 0), i + 1,
                        std::format(L"{}×{}", sizes[i].first, sizes[i].second).c_str());
        }
    } else {
        for (size_t i = 0; i < rates.size(); ++i)
            AppendMenuW(menu, MF_STRING | (rates[i] == s.fps ? MF_CHECKED : 0), i + 1,
                        std::to_wstring(rates[i]).c_str());
    }
    const float scale = dpi_ / 96;
    POINT corner{LONG((box.x + box.w) * scale), LONG((box.y + box.h) * scale)};
    ClientToScreen(window_, &corner);
    const int chosen = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTALIGN | TPM_NONOTIFY,
                                      corner.x, corner.y, 0, window_, nullptr);
    DestroyMenu(menu);
    if (chosen <= 0) return;
    const size_t index = size_t(chosen - 1);
    // La lista puede haber cambiado mientras el menu estaba abierto.
    if (element == Element::Resolution && index < sizes.size())
        Apply(controller_.SelectSize(sizes[index].first, sizes[index].second));
    else if (element == Element::Fps && index < rates.size())
        Apply(controller_.SelectFps(rates[index]));
}

void MainWindow::Activate(Element element) {
    if (!Enabled(element)) return;
    const Controls controls = controller_.CurrentControls();
    switch (element) {
        case Element::Camera:
            if (const auto next = controller_.NextCamera())
                Apply(controller_.SelectCamera(*next));
            break;
        case Element::Rotate:
            controller_.SelectRotation(Rotation((int(controller_.settings().rotation) + 1) % 4));
            ApplyTransform();
            break;
        case Element::Mirror:
            controller_.SelectMirror(!controller_.settings().mirror);
            ApplyTransform();
            break;
        case Element::Settings:
            panelOpen_ = !panelOpen_;
            hover_ = Element::None;
            if (!panelOpen_ && focus_ != Element::None) focus_ = Element::Settings;
            Redraw();
            break;
        case Element::Resolution:
        case Element::Fps: ChooseFromMenu(element); break;
        case Element::Focus: SendControls(controller_.SetFocusLocked(!controls.focusLocked)); break;
        case Element::Torch: SendControls(controller_.SetTorch(!controls.torch)); break;
        default: break;
    }
}

void MainWindow::SetSlider(Element element, int value) {
    const SliderView view = Slider(element);
    value = std::clamp(value, view.min, std::max(view.min, view.max));
    if (value == view.value) return;
    if (element == Element::Zoom) {
        SendControls(controller_.SetZoom(value / 10.0f));
    } else if (element == Element::Exposure) {
        SendControls(controller_.SetEv(value));
    } else {
        // Cambiar la calidad reinicia la camara: se aplica al soltar.
        pendingQuality_ = value;
        Redraw();
    }
}

void MainWindow::CommitQuality() {
    if (!pendingQuality_) return;
    const uint32_t bitrate = uint32_t(*pendingQuality_) * 1'000'000;
    pendingQuality_.reset();
    Apply(controller_.SelectBitrate(bitrate));
}

void MainWindow::DragTo(float x) {
    for (const auto& [element, box] : CurrentLayout().items) {
        if (element != dragging_) continue;
        const SliderView view = Slider(element);
        SetSlider(element, SliderValue(TrackOf(box), x, view.min, view.max));
    }
}

void MainWindow::EndDrag() {
    if (dragging_ == Element::None) return;
    dragging_ = Element::None;
    CommitQuality();
}

void MainWindow::OnMouseMove(float x, float y) {
    if (!trackingMouse_) {
        TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE, window_, 0};
        trackingMouse_ = TrackMouseEvent(&track) != FALSE;
    }
    if (dragging_ != Element::None) {
        DragTo(x);
        return;
    }
    const Element over = HitTest(CurrentLayout(), x, y);
    if (over != hover_) {
        hover_ = over;
        Redraw();
    }
}

void MainWindow::OnMouseDown(float x, float y) {
    const Element element = HitTest(CurrentLayout(), x, y);
    focusVisible_ = false;
    if (element == Element::None || !Enabled(element)) {
        Redraw();
        return;
    }
    focus_ = element;
    if (IsSlider(element)) {
        // Un clic en el nombre o en el valor solo enfoca: no cambia nada.
        for (const auto& [item, box] : CurrentLayout().items) {
            if (item != element || !OnSliderTrack(box, x, y)) continue;
            SetCapture(window_);
            dragging_ = element;
            DragTo(x);
        }
    } else {
        SetCapture(window_);
        pressed_ = element;
    }
    Redraw();
}

void MainWindow::OnMouseUp(float x, float y) {
    const Element pressed = pressed_;
    pressed_ = Element::None;
    EndDrag();
    if (GetCapture() == window_) ReleaseCapture();
    if (pressed != Element::None && HitTest(CurrentLayout(), x, y) == pressed) Activate(pressed);
}

void MainWindow::OnKeyDown(WPARAM key) {
    auto enabled = [this](Element element) { return Enabled(element); };
    if (key == VK_TAB) {
        CommitQuality();
        focus_ = NextFocus(CurrentLayout(), focus_, GetKeyState(VK_SHIFT) < 0, enabled);
        focusVisible_ = true;
        Redraw();
    } else if (key == VK_SPACE || key == VK_RETURN) {
        focusVisible_ = true;
        Activate(focus_);
    } else if (key == VK_ESCAPE && panelOpen_) {
        CommitQuality();
        Activate(Element::Settings);
    } else if (IsSlider(focus_) && Enabled(focus_)) {
        const int step = key == VK_LEFT || key == VK_DOWN   ? -1
                         : key == VK_RIGHT || key == VK_UP ? 1
                                                           : 0;
        if (step) {
            focusVisible_ = true;
            SetSlider(focus_, Slider(focus_).value + step);
        }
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

// Desde el hilo de decodificacion.
void MainWindow::OnPreview(const Nv12Frame& frame) {
    lastPreview_ = GetTickCount64();
    if (!visible_) return;
    {
        std::lock_guard lock(previewMutex_);
        FitInto(frame.View(), kPreviewW, kPreviewH, previewScaled_);
        ConvertToBgra(previewScaled_.View(), preview_);
    }
    if (!previewPending_.exchange(true)) PostMessageW(window_, kPreviewReady, 0, 0);
}

void MainWindow::OnTick() {
    phoneError_.OnFrame(lastPreview_);  // tambien con la ventana minimizada
    if (pipeline_) {
        const Stats stats = pipeline_->TakeStats();
        stats_ = link_ == LinkState::Connected
                     ? std::format(L"{:.0f} fps · {:.1f} Mbps\nDescartados: {}", stats.fps,
                                   stats.mbps, stats.dropped)
                     : L"";
    }
    // Sin fotogramas nuevos hay que repintar para quitar la imagen congelada.
    if (panelOpen_ || showingVideo_ != VideoRecent()) Redraw();
}

void MainWindow::StartVideo() {
    bus_ = FrameBusWriter::Create(DefaultBusPath(), controller_.settings().limits);
    if (!bus_) {
        cameraError_ = L"No se pudo preparar el video. Ejecuta el instalador.";
        return;
    }
    if (!virtualCamera_.Start()) cameraError_ = virtualCamera_.LastError();

    pipeline_ = std::make_unique<Pipeline>(*bus_, [this] {
        if (session_) session_->RequestKeyframe();
    });
    pipeline_->SetTransform(controller_.settings().rotation, controller_.settings().mirror);
    pipeline_->SetPreview([this](const Nv12Frame& frame) { OnPreview(frame); });

    if (adb_.empty()) {
        cameraError_ = L"No se encuentra adb.exe. Vuelve a instalar el programa.";
        return;
    }
    SessionEvents events;
    events.onState = [this](LinkState state) {
        Post([this, state] {
            link_ = state;
            if (state == LinkState::Connected) phoneError_.Clear();
            Redraw();
        });
    };
    events.onCaps = [this](const Caps& caps) {
        Post([this, caps] { Apply(controller_.OnCaps(caps)); });
    };
    events.onConfig = [this](const VideoConfig& config) { pipeline_->OnConfig(config); };
    events.onFrame = [this](VideoFrame frame) { pipeline_->OnFrame(std::move(frame)); };
    events.onStatus = [this](const Status& status) {
        Post([this, text = status.text] {
            phoneError_.Set(Wide(text), GetTickCount64());
            Redraw();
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
    const float x = ToUnits(GET_X_LPARAM(lParam)), y = ToUnits(GET_Y_LPARAM(lParam));
    switch (message) {
        case WM_MOUSEMOVE: OnMouseMove(x, y); return 0;
        case WM_MOUSELEAVE:
            trackingMouse_ = false;
            hover_ = Element::None;
            Redraw();
            return 0;
        case WM_LBUTTONDOWN: OnMouseDown(x, y); return 0;
        case WM_LBUTTONUP: OnMouseUp(x, y); return 0;
        case WM_CAPTURECHANGED:
            pressed_ = Element::None;
            EndDrag();
            return 0;
        case WM_SETCURSOR: {
            if (LOWORD(lParam) != HTCLIENT) break;
            SetCursor(LoadCursorW(
                nullptr, hover_ != Element::None && Enabled(hover_) ? IDC_HAND : IDC_ARROW));
            return TRUE;
        }
        case WM_KEYDOWN: OnKeyDown(wParam); return 0;
        case WM_KEYUP:
            if (wParam == VK_LEFT || wParam == VK_RIGHT || wParam == VK_UP || wParam == VK_DOWN)
                CommitQuality();
            return 0;
        case WM_TIMER: OnTick(); return 0;
        case WM_SIZE:
            visible_ = wParam != SIZE_MINIMIZED;
            if (visible_) renderer_.Resize(LOWORD(lParam), HIWORD(lParam), dpi_);
            return 0;
        case WM_PAINT: Paint(); return 0;
        case WM_ERASEBKGND: return 1;  // todo se dibuja en WM_PAINT
        case kRunTasks: RunTasks(); return 0;
        case kPreviewReady:
            previewPending_ = false;
            phoneError_.OnFrame(lastPreview_);
            Redraw();
            return 0;
        case WM_DESTROY:
            KillTimer(window_, kTick);
            Shutdown();
            Save();
            PostQuitMessage(0);
            return 0;
        default: break;
    }
    return DefWindowProcW(window_, message, wParam, lParam);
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
    const HINSTANCE instance = GetModuleHandleW(nullptr);
    WNDCLASSEXW type{};
    type.cbSize = sizeof(type);
    type.lpfnWndProc = Procedure;
    type.hInstance = instance;
    type.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(1));
    type.hIconSm = static_cast<HICON>(LoadImageW(instance, MAKEINTRESOURCEW(1), IMAGE_ICON,
                                                 GetSystemMetrics(SM_CXSMICON),
                                                 GetSystemMetrics(SM_CYSMICON), 0));
    type.lpszClassName = kWindowClass;
    RegisterClassExW(&type);

    dpi_ = float(GetDpiForSystem());
    const DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    RECT bounds{0, 0, LONG(std::lround(kClientW * dpi_ / 96)),
                LONG(std::lround(kClientH * dpi_ / 96))};
    AdjustWindowRectExForDpi(&bounds, style, FALSE, 0, UINT(dpi_));
    CreateWindowExW(0, kWindowClass, L"Webcam USB", style, CW_USEDEFAULT, CW_USEDEFAULT,
                    bounds.right - bounds.left, bounds.bottom - bounds.top, nullptr, nullptr,
                    instance, this);
    if (!window_ || !renderer_.Create(window_)) return 1;
    renderer_.Resize(0, 0, dpi_);

    const BOOL dark = TRUE;  // barra de titulo oscura
    DwmSetWindowAttribute(window_, DWMWA_USE_IMMERSIVE_DARK_MODE, &dark, sizeof(dark));

    StartVideo();
    SetTimer(window_, kTick, 1000, nullptr);
    ShowWindow(window_, SW_SHOWNORMAL);

    MSG message;
    while (GetMessageW(&message, nullptr, 0, 0) > 0) {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    return 0;
}

}  // namespace

int RunWindow(const std::filesystem::path& adb) { return MainWindow(adb).Run(); }

}  // namespace wcu
