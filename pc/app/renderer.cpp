#include "app/renderer.h"

#include <algorithm>

namespace wcu {
namespace {

constexpr uint32_t kBackground = 0x0F1115, kSurface = 0x181B22, kRail = 0x2A2F3A,
                   kText = 0xE8EAF0, kMuted = 0xA0A8BA, kAccent = 0x6F4EF2, kGood = 0x4ADEA8,
                   kDisabled = 0x5A6172, kHover = 0x242935, kVideo = 0x05060A,
                   kFocusRing = 0xB4A2FF, kWhite = 0xFFFFFF;

D2D1_RECT_F Rect(const Box& b) { return D2D1::RectF(b.x, b.y, b.x + b.w, b.y + b.h); }

const wchar_t* Label(Element element) {
    switch (element) {
        case Element::Camera: return L"Cámara";
        case Element::Rotate: return L"Girar";
        case Element::Mirror: return L"Espejo";
        case Element::Settings: return L"Ajustes";
        case Element::Resolution: return L"Resolución";
        case Element::Fps: return L"Fotogramas";
        case Element::Zoom: return L"Zoom";
        case Element::Exposure: return L"Luz";
        case Element::Quality: return L"Calidad";
        case Element::Focus: return L"Enfoque fijo";
        case Element::Torch: return L"Linterna";
        case Element::None: return L"";
    }
    return L"";
}

bool IsButton(Element e) {
    return e == Element::Camera || e == Element::Rotate || e == Element::Mirror ||
           e == Element::Settings;
}

}  // namespace

bool Renderer::Create(HWND window) {
    window_ = window;
    if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, factory_.put())) ||
        FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                                   reinterpret_cast<IUnknown**>(write_.put()))))
        return false;
    auto format = [&](const wchar_t* family, float size, DWRITE_FONT_WEIGHT weight,
                      winrt::com_ptr<IDWriteTextFormat>& result) {
        if (FAILED(write_->CreateTextFormat(family, nullptr, weight, DWRITE_FONT_STYLE_NORMAL,
                                            DWRITE_FONT_STRETCH_NORMAL, size, L"es-es",
                                            result.put())))
            return false;
        result->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        return true;
    };
    return format(L"Segoe UI", 15, DWRITE_FONT_WEIGHT_SEMI_BOLD, title_) &&
           format(L"Segoe UI", 13, DWRITE_FONT_WEIGHT_NORMAL, body_) &&
           format(L"Segoe UI", 12, DWRITE_FONT_WEIGHT_NORMAL, small_) &&
           format(L"Segoe UI", 16, DWRITE_FONT_WEIGHT_NORMAL, overlay_) &&
           format(L"Segoe Fluent Icons", 18, DWRITE_FONT_WEIGHT_NORMAL, icon_);
}

void Renderer::Resize(UINT width, UINT height, float dpi) {
    dpi_ = dpi;
    if (!target_) return;
    target_->SetDpi(dpi, dpi);
    if (FAILED(target_->Resize(D2D1::SizeU(width, height)))) DiscardTarget();
}

void Renderer::SetPreview(const uint32_t* bgra, uint32_t w, uint32_t h) {
    if (w == 0 || h == 0 || !bgra) {
        width_ = height_ = 0;
        return;
    }
    if (w != width_ || h != height_) bitmap_ = nullptr;
    width_ = w;
    height_ = h;
    pixels_.assign(bgra, bgra + size_t(w) * h);
    previewDirty_ = true;
}

bool Renderer::EnsureTarget() {
    if (target_) return true;
    RECT client{};
    GetClientRect(window_, &client);
    const auto properties = D2D1::RenderTargetProperties(
        D2D1_RENDER_TARGET_TYPE_DEFAULT, D2D1::PixelFormat(), dpi_, dpi_);
    if (FAILED(factory_->CreateHwndRenderTarget(
            properties,
            D2D1::HwndRenderTargetProperties(
                window_, D2D1::SizeU(client.right - client.left, client.bottom - client.top)),
            target_.put())))
        return false;
    if (FAILED(target_->CreateSolidColorBrush(D2D1::ColorF(kText), brush_.put()))) {
        DiscardTarget();
        return false;
    }
    return true;
}

// Tras perderse el dispositivo grafico todo se vuelve a crear en el siguiente dibujo.
void Renderer::DiscardTarget() {
    bitmap_ = nullptr;
    brush_ = nullptr;
    target_ = nullptr;
    previewDirty_ = true;
}

ID2D1SolidColorBrush* Renderer::Brush(uint32_t color, float alpha) {
    brush_->SetColor(D2D1::ColorF(color, alpha));
    return brush_.get();
}

void Renderer::Fill(const D2D1_RECT_F& area, uint32_t color, float radius, float alpha) {
    if (radius > 0)
        target_->FillRoundedRectangle(D2D1::RoundedRect(area, radius, radius),
                                      Brush(color, alpha));
    else
        target_->FillRectangle(area, Brush(color, alpha));
}

void Renderer::Circle(float x, float y, float radius, uint32_t color) {
    target_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(x, y), radius, radius), Brush(color));
}

void Renderer::Line(float x1, float y1, float x2, float y2, uint32_t color, float width) {
    target_->DrawLine(D2D1::Point2F(x1, y1), D2D1::Point2F(x2, y2), Brush(color), width);
}

void Renderer::Text(const std::wstring& text, const D2D1_RECT_F& area, IDWriteTextFormat* format,
                    uint32_t color, DWRITE_TEXT_ALIGNMENT align) {
    format->SetTextAlignment(align);
    target_->DrawTextW(text.c_str(), UINT32(text.size()), format, area, Brush(color),
                       D2D1_DRAW_TEXT_OPTIONS_CLIP);
}

// La misma figura que el icono, dibujada en un lienzo de 64.
void Renderer::DrawLogo(float x, float y, float size) {
    const float s = size / 64;
    Fill(D2D1::RectF(x, y, x + size, y + size), kAccent, 15 * s);
    target_->DrawEllipse(
        D2D1::Ellipse(D2D1::Point2F(x + 32 * s, y + 27 * s), 15 * s, 15 * s), Brush(kWhite),
        5 * s);
    Circle(x + 32 * s, y + 27 * s, 5 * s, kWhite);
    Line(x + 32 * s, y + 42 * s, x + 32 * s, y + 52 * s, kWhite, 5 * s);
    Line(x + 22 * s, y + 53 * s, x + 42 * s, y + 53 * s, kWhite, 5 * s);
}

void Renderer::DrawHeader(const Layout& layout, const UiState& state) {
    const Box& h = layout.header;
    DrawLogo(16, h.y + (h.h - 24) / 2, 24);
    Text(L"Webcam USB", D2D1::RectF(50, h.y, 250, h.y + h.h), title_.get(), kText);

    const D2D1_RECT_F pill =
        D2D1::RectF(h.w - 16 - 128, h.y + 9, h.w - 16, h.y + h.h - 9);
    Fill(pill, state.status.good ? 0x12332A : kSurface, (pill.bottom - pill.top) / 2);
    const float middle = (pill.top + pill.bottom) / 2;
    Circle(pill.left + 14, middle, 4, state.status.good ? kGood : kMuted);
    Text(state.status.pill, D2D1::RectF(pill.left + 24, pill.top, pill.right - 6, pill.bottom),
         small_.get(), state.status.good ? kGood : kMuted);
}

void Renderer::DrawPreview(const Layout& layout, const UiState& state) {
    const D2D1_RECT_F area = Rect(layout.preview);
    Fill(area, kVideo, 12);

    if (width_ && height_) {
        if (!bitmap_ &&
            FAILED(target_->CreateBitmap(
                D2D1::SizeU(width_, height_),
                D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,
                                                         D2D1_ALPHA_MODE_IGNORE)),
                bitmap_.put())))
            return;
        if (previewDirty_) {
            bitmap_->CopyFromMemory(nullptr, pixels_.data(), width_ * 4);
            previewDirty_ = false;
        }
        winrt::com_ptr<ID2D1BitmapBrush> fill;
        if (SUCCEEDED(target_->CreateBitmapBrush(bitmap_.get(), fill.put()))) {
            // Bordes redondeados: se rellena con la imagen como pincel.
            fill->SetTransform(
                D2D1::Matrix3x2F::Scale(layout.preview.w / float(width_),
                                        layout.preview.h / float(height_)) *
                D2D1::Matrix3x2F::Translation(area.left, area.top));
            target_->FillRoundedRectangle(D2D1::RoundedRect(area, 12, 12), fill.get());
        }
    } else if (state.status.overlay.empty()) {
        Text(L"Sin señal", area, overlay_.get(), kMuted, DWRITE_TEXT_ALIGNMENT_CENTER);
    }

    if (!state.status.overlay.empty()) {
        const float middle = (area.top + area.bottom) / 2;
        const D2D1_RECT_F note =
            D2D1::RectF(area.left + 40, middle - 40, area.right - 40, middle + 40);
        Fill(note, kBackground, 10, 0.86f);
        Text(state.status.overlay,
             D2D1::RectF(note.left + 16, note.top, note.right - 16, note.bottom), overlay_.get(),
             kText, DWRITE_TEXT_ALIGNMENT_CENTER);
    }
    if (!state.status.banner.empty()) {
        const D2D1_RECT_F strip = D2D1::RectF(area.left + 12, area.top + 10, area.right - 12,
                                              area.top + 40);
        Fill(strip, kAccent, 8, 0.94f);
        Text(state.status.banner, strip, small_.get(), kWhite, DWRITE_TEXT_ALIGNMENT_CENTER);
    }
}

// Dos triangulos enfrentados a un eje vertical.
void Renderer::DrawMirrorIcon(float x, float y, uint32_t color) {
    Line(x, y - 10, x, y - 6, color, 1.5f);
    Line(x, y - 2, x, y + 2, color, 1.5f);
    Line(x, y + 6, x, y + 10, color, 1.5f);
    for (float side : {-1.0f, 1.0f}) {
        Line(x + side * 4, y - 7, x + side * 4, y + 7, color, 1.5f);
        Line(x + side * 4, y + 7, x + side * 11, y + 7, color, 1.5f);
        Line(x + side * 11, y + 7, x + side * 4, y - 7, color, 1.5f);
    }
}

void Renderer::DrawButton(Element element, const Box& box, const UiState& state) {
    const bool enabled = !state.enabled || state.enabled(element);
    const bool active = (element == Element::Mirror && state.mirror) ||
                        (element == Element::Settings && state.panelOpen);
    const float x = box.x + box.w / 2, y = box.y + 24;
    Circle(x, y, 22,
           active ? kAccent : (state.hover == element && enabled ? kHover : kSurface));
    const uint32_t color = !enabled ? kDisabled : active ? kWhite : kText;
    if (element == Element::Mirror) {
        DrawMirrorIcon(x, y, color);
    } else {
        const wchar_t* glyph = element == Element::Camera   ? L"\xE722"
                               : element == Element::Rotate ? L"\xE7AD"
                                                            : L"\xE713";
        Text(glyph, D2D1::RectF(x - 22, y - 22, x + 22, y + 22), icon_.get(), color,
             DWRITE_TEXT_ALIGNMENT_CENTER);
    }
    Text(Label(element), D2D1::RectF(box.x, box.y + 50, box.x + box.w, box.y + box.h),
         small_.get(), enabled ? kMuted : kDisabled, DWRITE_TEXT_ALIGNMENT_CENTER);
}

void Renderer::DrawRow(Element element, const Box& box, const UiState& state) {
    const bool enabled = !state.enabled || state.enabled(element);
    const uint32_t label = enabled ? kText : kDisabled;
    const uint32_t value = enabled ? kMuted : kDisabled;
    if (state.hover == element && enabled)
        Fill(D2D1::RectF(box.x - 6, box.y, box.x + box.w + 6, box.y + box.h), kHover, 8);

    const SliderView* slider = element == Element::Zoom       ? &state.zoom
                               : element == Element::Exposure ? &state.exposure
                               : element == Element::Quality  ? &state.quality
                                                              : nullptr;
    const float textBottom = slider ? box.y + 30 : box.y + box.h;
    const D2D1_RECT_F line = D2D1::RectF(box.x, box.y, box.x + box.w, textBottom);
    Text(Label(element), line, body_.get(), label);

    if (slider) {
        Text(slider->text, line, body_.get(), value, DWRITE_TEXT_ALIGNMENT_TRAILING);
        const Box track = TrackOf(box);
        const float middle = track.y + track.h / 2;
        Fill(Rect(track), kRail, 2);
        if (!enabled) return;
        const float x = SliderX(track, slider->value, slider->min, slider->max);
        Fill(D2D1::RectF(track.x, track.y, x, track.y + track.h), kAccent, 2);
        Circle(x, middle, 7, kWhite);
    } else if (element == Element::Focus || element == Element::Torch) {
        const bool on = element == Element::Focus ? state.focusLocked : state.torch;
        const float right = box.x + box.w, middle = box.y + box.h / 2;
        Fill(D2D1::RectF(right - 34, middle - 10, right, middle + 10),
             on && enabled ? kAccent : kRail, 10);
        Circle(on ? right - 10 : right - 24, middle, 7, enabled ? kWhite : kDisabled);
    } else {
        const std::wstring& text =
            element == Element::Resolution ? state.resolution : state.fps;
        Text(text + L"  ▾", line, body_.get(), value, DWRITE_TEXT_ALIGNMENT_TRAILING);
    }
}

void Renderer::Draw(const Layout& layout, const UiState& state) {
    if (!EnsureTarget()) return;
    target_->BeginDraw();
    target_->Clear(D2D1::ColorF(kBackground));

    DrawHeader(layout, state);
    DrawPreview(layout, state);
    if (layout.panel.w > 0) {
        Fill(Rect(layout.panel), kSurface);
        const float bottom = layout.panel.y + layout.panel.h;
        Text(state.stats,
             D2D1::RectF(layout.panel.x + 16, bottom - 52, layout.panel.x + layout.panel.w - 16,
                         bottom - 8),
             small_.get(), kMuted);
    }
    for (const auto& [element, box] : layout.items) {
        if (IsButton(element))
            DrawButton(element, box, state);
        else
            DrawRow(element, box, state);
        if (state.focusVisible && state.focus == element)
            target_->DrawRoundedRectangle(
                D2D1::RoundedRect(
                    D2D1::RectF(box.x - 5, box.y - 1, box.x + box.w + 5, box.y + box.h + 1), 10,
                    10),
                Brush(kFocusRing), 2);
    }
    if (target_->EndDraw() == D2DERR_RECREATE_TARGET) DiscardTarget();
}

}  // namespace wcu
