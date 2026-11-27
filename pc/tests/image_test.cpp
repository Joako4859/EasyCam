#include <algorithm>
#include <cstdint>
#include <set>
#include <vector>

#include "check.h"
#include "common/image.h"

using namespace wcu;
using Bytes = std::vector<uint8_t>;

namespace {

// 4x2: dos muestras de croma una al lado de la otra.
const Bytes kY = {1, 2, 3, 4, 5, 6, 7, 8};
const Bytes kUv = {10, 11, 20, 21};

Nv12View Pattern() { return {kY.data(), kUv.data(), 4, 2, 4}; }

Bytes Luma(const Nv12Frame& f) {
    return Bytes(f.data.begin(), f.data.begin() + size_t(f.width) * f.height);
}
Bytes Chroma(const Nv12Frame& f) {
    return Bytes(f.data.begin() + size_t(f.width) * f.height, f.data.end());
}
uint8_t Y(const Nv12Frame& f, uint32_t x, uint32_t y) { return f.data[size_t(y) * f.width + x]; }
uint8_t U(const Nv12Frame& f, uint32_t x, uint32_t y) {
    return f.data[size_t(f.width) * f.height + size_t(y / 2) * f.width + (x / 2) * 2];
}

Nv12Frame Solid(uint32_t w, uint32_t h, uint8_t y, uint8_t u, uint8_t v) {
    Nv12Frame f;
    f.width = w;
    f.height = h;
    f.data.assign(size_t(w) * h * 3 / 2, y);
    for (size_t i = size_t(w) * h; i + 1 < f.data.size(); i += 2) {
        f.data[i] = u;
        f.data[i + 1] = v;
    }
    return f;
}

void rotations() {
    Nv12Frame out;
    Transform(Pattern(), Rotation::R0, false, out);
    CHECK(out.width == 4 && out.height == 2 && Luma(out) == kY && Chroma(out) == kUv);

    Transform(Pattern(), Rotation::R90, false, out);
    CHECK(out.width == 2 && out.height == 4);
    CHECK(Luma(out) == Bytes{5, 1, 6, 2, 7, 3, 8, 4});
    CHECK(Chroma(out) == Bytes{10, 11, 20, 21});

    Transform(Pattern(), Rotation::R180, false, out);
    CHECK(out.width == 4 && out.height == 2);
    CHECK(Luma(out) == Bytes{8, 7, 6, 5, 4, 3, 2, 1});
    CHECK(Chroma(out) == Bytes{20, 21, 10, 11});

    Transform(Pattern(), Rotation::R270, false, out);
    CHECK(out.width == 2 && out.height == 4);
    CHECK(Luma(out) == Bytes{4, 8, 3, 7, 2, 6, 1, 5});
    CHECK(Chroma(out) == Bytes{20, 21, 10, 11});
}

void mirror() {
    Nv12Frame out;
    Transform(Pattern(), Rotation::R0, true, out);
    CHECK(Luma(out) == Bytes{4, 3, 2, 1, 8, 7, 6, 5});
    CHECK(Chroma(out) == Bytes{20, 21, 10, 11});

    // Primero rota y despues refleja.
    Transform(Pattern(), Rotation::R90, true, out);
    CHECK(Luma(out) == Bytes{1, 5, 2, 6, 3, 7, 4, 8});
}

void transform_with_stride() {
    const Bytes y = {1, 2, 3, 4, 99, 99, 5, 6, 7, 8, 99, 99};
    const Bytes uv = {10, 11, 20, 21, 99, 99};
    Nv12Frame out;
    Transform({y.data(), uv.data(), 4, 2, 6}, Rotation::R180, false, out);
    CHECK(Luma(out) == Bytes{8, 7, 6, 5, 4, 3, 2, 1});
    CHECK(Chroma(out) == Bytes{20, 21, 10, 11});
}

// Compara con la definicion pixel a pixel, con tamanos que no son multiplos de los
// bloques internos y filas con relleno.
void transforms_match_definition() {
    for (auto [w, h] : {std::pair<uint32_t, uint32_t>{2, 2}, {70, 38}, {130, 66}, {64, 128}}) {
        const uint32_t stride = w + 6;
        Bytes y(size_t(stride) * h), uv(size_t(stride) * h / 2);
        for (size_t i = 0; i < y.size(); ++i) y[i] = uint8_t(i * 7 + i / 251);
        for (size_t i = 0; i < uv.size(); ++i) uv[i] = uint8_t(i * 11 + i / 241);
        for (Rotation r : {Rotation::R0, Rotation::R90, Rotation::R180, Rotation::R270}) {
            for (bool mirrored : {false, true}) {
                Nv12Frame out;
                Transform({y.data(), uv.data(), w, h, stride}, r, mirrored, out);
                const bool swap = r == Rotation::R90 || r == Rotation::R270;
                const uint32_t ow = swap ? h : w, oh = swap ? w : h;
                CHECK(out.width == ow && out.height == oh);
                int wrong = 0;
                for (uint32_t plane = 0; plane < 2; ++plane) {
                    const uint32_t d = plane + 1;  // la croma va a mitad de resolucion
                    const uint32_t pw = w / d, ph = h / d, bytes = d;
                    for (uint32_t oy = 0; oy < oh / d; ++oy) {
                        for (uint32_t ox = 0; ox < ow / d; ++ox) {
                            const uint32_t rx = mirrored ? ow / d - 1 - ox : ox;
                            uint32_t sx = rx, sy = oy;
                            if (r == Rotation::R90) { sx = oy; sy = ph - 1 - rx; }
                            if (r == Rotation::R180) { sx = pw - 1 - rx; sy = ph - 1 - oy; }
                            if (r == Rotation::R270) { sx = pw - 1 - oy; sy = rx; }
                            const uint8_t* source = (plane ? uv.data() : y.data()) + size_t(sy) * stride + size_t(sx) * bytes;
                            const size_t base = plane ? size_t(ow) * oh : 0;
                            const uint8_t* target = out.data.data() + base + size_t(oy) * ow + size_t(ox) * bytes;
                            for (uint32_t b = 0; b < bytes; ++b) wrong += source[b] != target[b];
                        }
                    }
                }
                CHECK(wrong == 0);
            }
        }
    }
}

void fit_portrait_into_landscape() {
    Nv12Frame src = Solid(1080, 1920, 200, 90, 160);
    Nv12Frame out;
    FitInto(src.View(), 1920, 1080, out);
    CHECK(out.width == 1920 && out.height == 1080);
    CHECK(out.data.size() == size_t(1920) * 1080 * 3 / 2);
    CHECK(Y(out, 0, 0) == 16 && U(out, 0, 0) == 128);
    CHECK(Y(out, 1919, 1079) == 16);
    CHECK(Y(out, 960, 540) == 200 && U(out, 960, 540) == 90);
    // Ancho util: 1080 * 1080 / 1920 = 607,5 -> 608, centrado.
    CHECK(Y(out, 655, 540) == 16 && Y(out, 656, 540) == 200);
    CHECK(Y(out, 1263, 540) == 200 && Y(out, 1264, 540) == 16);
}

void fit_upscale() {
    Nv12Frame src = Solid(640, 480, 77, 60, 70);
    Nv12Frame out;
    FitInto(src.View(), 1920, 1080, out);
    CHECK(Y(out, 239, 540) == 16 && Y(out, 240, 0) == 77 && Y(out, 1679, 1079) == 77);
    CHECK(Y(out, 1680, 540) == 16);
}

void fit_same_size() {
    Nv12Frame out;
    FitInto(Pattern(), 4, 2, out);
    CHECK(Luma(out) == kY && Chroma(out) == kUv);
}

void fit_downscale_keeps_gradient() {
    Nv12Frame src = Solid(1280, 720, 0, 128, 128);
    for (uint32_t y = 0; y < 720; ++y)
        for (uint32_t x = 0; x < 1280; ++x) src.data[size_t(y) * 1280 + x] = uint8_t(x / 5);
    Nv12Frame out;
    FitInto(src.View(), 640, 360, out);
    CHECK(Y(out, 0, 0) <= 1);
    CHECK(Y(out, 320, 180) >= 126 && Y(out, 320, 180) <= 130);
    CHECK(Y(out, 639, 359) >= 253);
}

// Para la vista previa de la ventana.
void bgra() {
    Nv12Frame f = Solid(4, 2, 235, 128, 128);
    std::vector<uint32_t> out;
    ConvertToBgra(f.View(), out);
    CHECK(out.size() == 8 && out[0] == 0xFFFFFFFF && out[7] == 0xFFFFFFFF);
    f = Solid(4, 2, 16, 128, 128);
    ConvertToBgra(f.View(), out);
    CHECK(out[0] == 0xFF000000);
    f = Solid(4, 2, 81, 90, 240);  // rojo
    ConvertToBgra(f.View(), out);
    const uint32_t r = (out[3] >> 16) & 255, g = (out[3] >> 8) & 255, b = out[3] & 255;
    CHECK(r >= 250 && g <= 5 && b <= 5);
}

void placeholder() {
    Nv12Frame out;
    RenderPlaceholder(640, 480, out);
    CHECK(out.width == 640 && out.height == 480);
    CHECK(out.data.size() == 460800);
    Bytes luma = Luma(out);
    CHECK(std::set<uint8_t>(luma.begin(), luma.end()).size() >= 2);
    Bytes chroma = Chroma(out);
    CHECK(std::all_of(chroma.begin(), chroma.end(), [](uint8_t b) { return b == 128; }));
    // El texto queda dentro de la imagen y centrado: los bordes son fondo.
    CHECK(Y(out, 0, 0) == Y(out, 639, 479));

    for (auto [w, h] : {std::pair<uint32_t, uint32_t>{64, 48}, {16, 16}, {720, 1280}, {3840, 2160}}) {
        RenderPlaceholder(w, h, out);
        CHECK(out.data.size() == size_t(w) * h * 3 / 2);
    }
}

}  // namespace

int main() {
    rotations();
    mirror();
    transform_with_stride();
    transforms_match_definition();
    fit_portrait_into_landscape();
    fit_upscale();
    fit_same_size();
    fit_downscale_keeps_gradient();
    placeholder();
    bgra();
    return check_result();
}
