// Dibuja la ventana con Direct2D a partir de la disposicion y el estado.
#pragma once
#include <windows.h>
#include <unknwn.h>

#include <d2d1.h>
#include <dwrite.h>
#include <winrt/base.h>

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "app/ui_model.h"

namespace wcu {

struct SliderView {
    int min = 0, max = 0, value = 0;
    std::wstring text;
};

struct UiState {
    bool panelOpen = false;
    Element focus = Element::None;
    Element hover = Element::None;
    bool focusVisible = false;
    ViewStatus status{};
    std::wstring resolution, fps, stats;
    SliderView zoom, exposure, quality;
    bool mirror = false, focusLocked = false, torch = false;
    std::function<bool(Element)> enabled;
};

class Renderer {
public:
    bool Create(HWND window);
    void Resize(UINT width, UINT height, float dpi);  // pixeles
    // Imagen de la vista previa en BGRA; w == 0 la quita.
    void SetPreview(const uint32_t* bgra, uint32_t w, uint32_t h);
    void Draw(const Layout& layout, const UiState& state);

private:
    bool EnsureTarget();
    void DiscardTarget();

    void Fill(const D2D1_RECT_F& area, uint32_t color, float radius = 0, float alpha = 1);
    void Circle(float x, float y, float radius, uint32_t color);
    void Line(float x1, float y1, float x2, float y2, uint32_t color, float width);
    void Text(const std::wstring& text, const D2D1_RECT_F& area, IDWriteTextFormat* format,
              uint32_t color, DWRITE_TEXT_ALIGNMENT align = DWRITE_TEXT_ALIGNMENT_LEADING);
    ID2D1SolidColorBrush* Brush(uint32_t color, float alpha = 1);

    void DrawLogo(float x, float y, float size);
    void DrawHeader(const Layout& layout, const UiState& state);
    void DrawPreview(const Layout& layout, const UiState& state);
    void DrawButton(Element element, const Box& box, const UiState& state);
    void DrawMirrorIcon(float x, float y, uint32_t color);
    void DrawRow(Element element, const Box& box, const UiState& state);

    HWND window_ = nullptr;
    float dpi_ = 96;
    winrt::com_ptr<ID2D1Factory> factory_;
    winrt::com_ptr<IDWriteFactory> write_;
    winrt::com_ptr<IDWriteTextFormat> title_, body_, small_, overlay_, icon_;
    winrt::com_ptr<ID2D1HwndRenderTarget> target_;
    winrt::com_ptr<ID2D1SolidColorBrush> brush_;
    winrt::com_ptr<ID2D1Bitmap> bitmap_;
    std::vector<uint32_t> pixels_;
    uint32_t width_ = 0, height_ = 0;
    bool previewDirty_ = false;
};

}  // namespace wcu
