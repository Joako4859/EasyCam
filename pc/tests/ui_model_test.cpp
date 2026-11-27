#include <windows.h>

#include <cmath>
#include <vector>

#include "app/controller.h"
#include "app/ui_model.h"
#include "check.h"

using namespace wcu;

namespace {

constexpr float kW = 960, kH = 600;

bool Inside(const Box& b) { return b.x >= 0 && b.y >= 0 && b.x + b.w <= kW && b.y + b.h <= kH; }
bool Overlap(const Box& a, const Box& b) {
    return a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h;
}
std::vector<Element> Elements(const Layout& layout) {
    std::vector<Element> all;
    for (const auto& [element, box] : layout.items) all.push_back(element);
    return all;
}

void check_items(const Layout& layout) {
    for (size_t i = 0; i < layout.items.size(); ++i) {
        const auto& [element, box] = layout.items[i];
        CHECK(Inside(box) && box.w >= 40 && box.h >= 36);
        CHECK(!Overlap(box, layout.preview));
        CHECK(HitTest(layout, box.x + box.w / 2, box.y + box.h / 2) == element);
        for (size_t j = i + 1; j < layout.items.size(); ++j)
            CHECK(!Overlap(box, layout.items[j].second));
    }
    CHECK(Inside(layout.preview) && Inside(layout.header));
    CHECK(!Overlap(layout.header, layout.preview));
    CHECK(std::abs(layout.preview.w / layout.preview.h - 16.0f / 9) < 0.018f);
    CHECK(HitTest(layout, 2, 2) == Element::None);
}

void layout_closed() {
    const Layout layout = ComputeLayout(kW, kH, false);
    CHECK((Elements(layout) == std::vector<Element>{Element::Camera, Element::Rotate,
                                                    Element::Mirror, Element::Settings}));
    CHECK(layout.preview.w * layout.preview.h >= 0.6f * kW * kH);
    CHECK(layout.panel.w == 0);
    check_items(layout);
}

void layout_open() {
    const Layout layout = ComputeLayout(kW, kH, true);
    CHECK(layout.items.size() == 11);
    CHECK((Elements(layout) ==
           std::vector<Element>{Element::Camera, Element::Rotate, Element::Mirror,
                                Element::Settings, Element::Resolution, Element::Fps,
                                Element::Zoom, Element::Exposure, Element::Quality,
                                Element::Focus, Element::Torch}));
    CHECK(Inside(layout.panel) && !Overlap(layout.panel, layout.preview));
    check_items(layout);
    for (const auto& [element, box] : layout.items) {
        if (element == Element::Zoom || element == Element::Exposure ||
            element == Element::Quality) {
            const Box track = TrackOf(box);
            CHECK(track.x >= box.x && track.x + track.w <= box.x + box.w && track.w > 100);
            CHECK(track.y >= box.y && track.y + track.h <= box.y + box.h);
        }
    }
}

void sliders() {
    const Box track{100, 50, 200, 4};
    CHECK(SliderValue(track, 100, 4, 60) == 4);
    CHECK(SliderValue(track, 300, 4, 60) == 60);
    CHECK(SliderValue(track, -50, 4, 60) == 4);
    CHECK(SliderValue(track, 999, 4, 60) == 60);
    // La exposicion en 0 queda en el centro (en la ventana anterior aparecia a la izquierda).
    CHECK(std::abs(SliderX(track, 0, -12, 12) - 200) < 0.01f);
    CHECK(SliderValue(track, 200, -12, 12) == 0);
    for (int v = -12; v <= 12; ++v)
        CHECK(SliderValue(track, SliderX(track, v, -12, 12), -12, 12) == v);
    CHECK(SliderValue(track, 250, 5, 5) == 5);
    CHECK(SliderX(track, 5, 5, 5) == 100);
    CHECK(SliderX(track, 99, -12, 12) == 300);
}

// Un clic en el nombre o en el valor no mueve el control: solo el riel y su boton.
void slider_hit_area() {
    const Layout layout = ComputeLayout(kW, kH, true);
    for (const auto& [element, box] : layout.items) {
        if (element != Element::Zoom && element != Element::Exposure &&
            element != Element::Quality)
            continue;
        const Box track = TrackOf(box);
        const float middle = track.y + track.h / 2;
        CHECK(!OnSliderTrack(box, box.x + 24, box.y + 12));          // el nombre
        CHECK(!OnSliderTrack(box, box.x + box.w - 20, box.y + 12));  // el valor
        CHECK(!OnSliderTrack(box, track.x + track.w / 2, box.y + box.h - 2));
        CHECK(OnSliderTrack(box, track.x + track.w / 2, middle));
        CHECK(OnSliderTrack(box, track.x + 1, middle - 9));
        CHECK(OnSliderTrack(box, track.x - 6, middle));            // el boton en el extremo
        CHECK(OnSliderTrack(box, track.x + track.w + 6, middle + 9));
    }
}

// Un error se quita cuando vuelve el video y no reaparece en el siguiente corte.
void phone_error() {
    PhoneError error;
    CHECK(error.Text().empty());
    error.Set(L"x", 10000);
    error.OnFrame(0);      // aun no llego ningun fotograma
    error.OnFrame(9900);   // anterior al error
    error.OnFrame(10200);  // ya iba de camino cuando llego el error
    CHECK(error.Text() == L"x");
    error.OnFrame(11000);
    CHECK(error.Text().empty());
    CHECK(DescribeView({LinkState::Connected, false, error.Text(), L"", false}).overlay.empty());
    error.Set(L"y", 20000);
    CHECK(error.Text() == L"y");
    error.Clear();
    CHECK(error.Text().empty());
}

void focus() {
    const Layout layout = ComputeLayout(kW, kH, true);
    auto all = [](Element) { return true; };
    auto no_torch_or_rotate = [](Element e) {
        return e != Element::Torch && e != Element::Rotate;
    };
    CHECK(NextFocus(layout, Element::None, false, all) == Element::Camera);
    CHECK(NextFocus(layout, Element::None, true, all) == Element::Torch);
    CHECK(NextFocus(layout, Element::Camera, false, no_torch_or_rotate) == Element::Mirror);
    CHECK(NextFocus(layout, Element::Focus, false, no_torch_or_rotate) == Element::Camera);
    CHECK(NextFocus(layout, Element::Camera, true, no_torch_or_rotate) == Element::Focus);
    CHECK(NextFocus(layout, Element::Camera, false, [](Element) { return false; }) ==
          Element::None);
    // El panel se cerro y el elemento enfocado ya no existe.
    CHECK(NextFocus(ComputeLayout(kW, kH, false), Element::Zoom, false, all) == Element::Camera);
}

void status() {
    ViewStatus s = DescribeView({LinkState::Connected, true, L"", L"", false});
    CHECK(s.pill == L"Conectado" && s.good && s.overlay.empty() && s.banner.empty());
    s = DescribeView({LinkState::NoDevice, false, L"", L"", false});
    CHECK(s.pill == L"Sin conexión" && !s.good);
    CHECK(s.overlay == L"Conecta el celular por USB con la depuración USB activada.");
    CHECK(DescribeView({LinkState::Unauthorized, false, L"", L"", false}).overlay ==
          L"Autoriza esta PC en la pantalla del celular.");
    CHECK(DescribeView({LinkState::AppNotRunning, false, L"", L"", false}).overlay ==
          L"Abre Webcam USB en el celular y toca Iniciar.");
    CHECK(DescribeView({LinkState::VersionMismatch, false, L"", L"", false}).overlay ==
          L"El programa y la app son de versiones distintas. Actualiza ambos.");
    CHECK(DescribeView({LinkState::Connected, false, L"x", L"", false}).overlay ==
          L"Celular: x");
    // El video volvio: el error viejo desaparece.
    CHECK(DescribeView({LinkState::Connected, true, L"x", L"", false}).overlay.empty());
    CHECK(DescribeView({LinkState::NoDevice, false, L"x", L"sin camara", false}).overlay ==
          L"sin camara");
    CHECK(DescribeView({LinkState::Connected, true, L"", L"", true}).banner ==
          L"Reinicia el programa para ofrecer más calidad en la cámara.");
}

void next_camera() {
    const CameraInfo rear{"0", 1, 1, 8, -12, 12, 0.5f, true, true, {{1920, 1080, 30}}};
    const CameraInfo front{"1", 0, 1, 4, -6, 6, 0.5f, false, false, {{1920, 1080, 30}}};
    CameraInfo empty = front;
    empty.id = "2";
    empty.modes.clear();
    Controller c{Settings{}};
    CHECK(!c.NextCamera().has_value());
    c.OnCaps(Caps{{rear, empty, front}});  // empieza en la frontal
    CHECK(c.NextCamera() == "0");
    c.SelectCamera("0");
    CHECK(c.NextCamera() == "1");
    Controller single{Settings{}};
    single.OnCaps(Caps{{front, empty}});
    CHECK(!single.NextCamera().has_value());
}

}  // namespace

int main() {
    layout_closed();
    layout_open();
    sliders();
    slider_hit_area();
    phone_error();
    focus();
    status();
    next_camera();
    return check_result();
}
