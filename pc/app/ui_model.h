// Disposicion, clics, teclado y textos de la ventana, sin dibujar nada.
// Todas las medidas estan en unidades de 96 ppp.
#pragma once
#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <vector>

#include "app/session.h"

namespace wcu {

enum class Element {
    None, Camera, Rotate, Mirror, Settings,
    Resolution, Fps, Zoom, Exposure, Quality, Focus, Torch,
};

struct Box {
    float x, y, w, h;
    bool Contains(float px, float py) const {
        return px >= x && px < x + w && py >= y && py < y + h;
    }
};

struct Layout {
    Box header, preview, panel;  // panel.w == 0 si esta cerrado
    std::vector<std::pair<Element, Box>> items;  // en orden de tabulacion
};

Layout ComputeLayout(float width, float height, bool panelOpen);
Element HitTest(const Layout& layout, float x, float y);

Box TrackOf(const Box& item);  // riel de un control deslizante
// true si un clic ahi debe mover el control (el riel y su boton, no el texto).
bool OnSliderTrack(const Box& item, float x, float y);
int SliderValue(const Box& track, float x, int min, int max);
float SliderX(const Box& track, int value, int min, int max);

// Siguiente elemento habilitado al pulsar Tab (o Mayus+Tab).
Element NextFocus(const Layout& layout, Element current, bool backwards,
                  const std::function<bool(Element)>& enabled);

struct ViewInput {
    LinkState link;
    bool videoRecent;
    std::wstring phoneError, cameraError;
    bool needsRestart;
};

struct ViewStatus {
    std::wstring pill;     // estado corto de la cabecera
    bool good;             // conectado
    std::wstring overlay;  // instruccion o error sobre la imagen
    std::wstring banner;   // aviso en franja
};

ViewStatus DescribeView(const ViewInput& input);

// Ultimo error que informo el celular; se descarta cuando vuelve a llegar video.
class PhoneError {
public:
    void Set(std::wstring text, uint64_t nowMs) {
        text_ = std::move(text);
        since_ = nowMs;
    }
    void OnFrame(uint64_t frameMs);  // momento del ultimo fotograma recibido
    void Clear() { text_.clear(); }
    const std::wstring& Text() const { return text_; }

private:
    std::wstring text_;
    uint64_t since_ = 0;
};

}  // namespace wcu
