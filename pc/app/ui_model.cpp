#include "app/ui_model.h"

#include <algorithm>
#include <cmath>

namespace wcu {
namespace {

constexpr float kHeader = 44, kButtonsRow = 84, kPanel = 260, kMargin = 16;
constexpr float kButtonW = 76, kButtonH = 70, kButtonGap = 16;
constexpr float kRow = 40, kSliderRow = 56, kRowGap = 6;

const wchar_t* LinkText(LinkState state) {
    switch (state) {
        case LinkState::NoDevice:
            return L"Conecta el celular por USB con la depuración USB activada.";
        case LinkState::Unauthorized: return L"Autoriza esta PC en la pantalla del celular.";
        case LinkState::AppNotRunning: return L"Abre Webcam USB en el celular y toca Iniciar.";
        case LinkState::VersionMismatch:
            return L"El programa y la app son de versiones distintas. Actualiza ambos.";
        case LinkState::Connected: return L"";
    }
    return L"";
}

float Fraction(const Box& track, float x) {
    return track.w > 0 ? std::clamp((x - track.x) / track.w, 0.0f, 1.0f) : 0.0f;
}

}  // namespace

Layout ComputeLayout(float width, float height, bool panelOpen) {
    Layout layout{};
    layout.header = {0, 0, width, kHeader};
    const float areaWidth = panelOpen ? width - kPanel : width;

    // La imagen, lo mas grande posible en 16:9 y centrada sobre los botones.
    const float availableW = areaWidth - 2 * kMargin;
    const float availableH = height - kHeader - kButtonsRow;
    float w = availableW, h = w * 9 / 16;
    if (h > availableH) {
        h = availableH;
        w = h * 16 / 9;
    }
    layout.preview = {(areaWidth - w) / 2, kHeader + (availableH - h) / 2, w, h};

    const Element buttons[] = {Element::Camera, Element::Rotate, Element::Mirror,
                               Element::Settings};
    float x = (areaWidth - (4 * kButtonW + 3 * kButtonGap)) / 2;
    const float y = height - kButtonsRow + 6;
    for (Element button : buttons) {
        layout.items.push_back({button, {x, y, kButtonW, kButtonH}});
        x += kButtonW + kButtonGap;
    }

    if (panelOpen) {
        layout.panel = {areaWidth, kHeader, kPanel, height - kHeader};
        float top = kHeader + 8;
        const std::pair<Element, float> rows[] = {
            {Element::Resolution, kRow}, {Element::Fps, kRow},
            {Element::Zoom, kSliderRow}, {Element::Exposure, kSliderRow},
            {Element::Quality, kSliderRow}, {Element::Focus, kRow},
            {Element::Torch, kRow}};
        for (const auto& [element, rowHeight] : rows) {
            layout.items.push_back(
                {element, {areaWidth + kMargin, top, kPanel - 2 * kMargin, rowHeight}});
            top += rowHeight + kRowGap;
        }
    }
    return layout;
}

Element HitTest(const Layout& layout, float x, float y) {
    for (const auto& [element, box] : layout.items)
        if (box.Contains(x, y)) return element;
    return Element::None;
}

Box TrackOf(const Box& item) { return {item.x + 8, item.y + 38, item.w - 16, 4}; }

bool OnSliderTrack(const Box& item, float x, float y) {
    constexpr float kReachX = 10, kReachY = 10;
    const Box track = TrackOf(item);
    const float middle = track.y + track.h / 2;
    return x >= track.x - kReachX && x <= track.x + track.w + kReachX &&
           y >= middle - kReachY && y <= middle + kReachY;
}

int SliderValue(const Box& track, float x, int min, int max) {
    if (max <= min) return min;
    return int(std::lround(min + Fraction(track, x) * float(max - min)));
}

float SliderX(const Box& track, int value, int min, int max) {
    if (max <= min) return track.x;
    const float fraction = std::clamp(float(value - min) / float(max - min), 0.0f, 1.0f);
    return track.x + fraction * track.w;
}

Element NextFocus(const Layout& layout, Element current, bool backwards,
                  const std::function<bool(Element)>& enabled) {
    const int count = int(layout.items.size());
    int at = -1;
    for (int i = 0; i < count; ++i)
        if (layout.items[i].first == current) at = i;
    for (int step = 1; step <= count; ++step) {
        int index;
        if (at < 0)
            index = backwards ? count - step : step - 1;
        else
            index = ((backwards ? at - step : at + step) % count + count) % count;
        const Element candidate = layout.items[index].first;
        if (enabled(candidate)) return candidate;
    }
    return Element::None;
}

// Los fotogramas que ya iban de camino cuando llego el error no cuentan.
void PhoneError::OnFrame(uint64_t frameMs) {
    if (!text_.empty() && frameMs > since_ + 500) text_.clear();
}

ViewStatus DescribeView(const ViewInput& input) {
    ViewStatus status;
    status.good = input.link == LinkState::Connected;
    status.pill = status.good ? L"Conectado" : L"Sin conexión";
    if (!input.cameraError.empty())
        status.overlay = input.cameraError;
    else if (!status.good)
        status.overlay = LinkText(input.link);
    else if (!input.videoRecent && !input.phoneError.empty())
        status.overlay = L"Celular: " + input.phoneError;
    if (input.needsRestart)
        status.banner = L"Reinicia el programa para ofrecer más calidad en la cámara.";
    return status;
}

}  // namespace wcu
