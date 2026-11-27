#include "common/image.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <vector>

namespace wcu {
namespace {

constexpr uint8_t kBlackY = 16;
constexpr uint8_t kNeutralUv = 128;

void Resize(Nv12Frame& out, uint32_t width, uint32_t height) {
    out.width = width;
    out.height = height;
    out.data.resize(size_t(width) * height * 3 / 2);
}

// Un plano de elementos del tipo Element (un byte de Y, o el par UV en dos bytes).
// Debe ser rapido: en 4K quedan pocos milisegundos por fotograma.
template <class Element>
void TransformPlane(const uint8_t* src, uint32_t srcStride, uint32_t width, uint32_t height,
                    Rotation r, bool mirror, uint8_t* dst) {
    const bool swap = r == Rotation::R90 || r == Rotation::R270;
    const uint32_t outW = swap ? height : width;
    const uint32_t outH = swap ? width : height;

    // Origen del pixel (0,0) de salida y cuanto se avanza en la fuente al moverse un
    // pixel a la derecha (dx) o una fila hacia abajo (dy), en bytes.
    const ptrdiff_t pixel = sizeof(Element), row = srcStride;
    const ptrdiff_t lastColumn = ptrdiff_t(width - 1) * pixel;
    const ptrdiff_t lastRow = ptrdiff_t(height - 1) * row;
    ptrdiff_t origin = 0, dx = pixel, dy = row;
    switch (r) {
        case Rotation::R0:
            if (mirror) origin = lastColumn, dx = -pixel;
            break;
        case Rotation::R180:
            origin = lastRow + (mirror ? 0 : lastColumn);
            dx = mirror ? pixel : -pixel;
            dy = -row;
            break;
        case Rotation::R90:
            origin = mirror ? 0 : lastRow;
            dx = mirror ? row : -row;
            dy = pixel;
            break;
        case Rotation::R270:
            origin = lastColumn + (mirror ? lastRow : 0);
            dx = mirror ? -row : row;
            dy = -pixel;
            break;
    }
    const uint8_t* start = src + origin;
    Element* out = reinterpret_cast<Element*>(dst);

    if (!swap) {
        // Las filas siguen siendo filas: se copian o se invierten enteras.
        for (uint32_t y = 0; y < outH; ++y, out += outW) {
            const Element* first = reinterpret_cast<const Element*>(start + ptrdiff_t(y) * dy);
            if (dx > 0)
                std::memcpy(out, first, size_t(outW) * sizeof(Element));
            else
                std::reverse_copy(first - (outW - 1), first + 1, out);
        }
        return;
    }
    // Al girar 90 grados se recorre por bloques para aprovechar la cache.
    constexpr uint32_t kBlock = 32;
    for (uint32_t top = 0; top < outH; top += kBlock) {
        const uint32_t bottom = std::min(top + kBlock, outH);
        for (uint32_t left = 0; left < outW; left += kBlock) {
            const uint32_t right = std::min(left + kBlock, outW);
            for (uint32_t y = top; y < bottom; ++y) {
                const uint8_t* from = start + ptrdiff_t(y) * dy + ptrdiff_t(left) * dx;
                Element* to = out + size_t(y) * outW + left;
                for (uint32_t x = left; x < right; ++x, from += dx)
                    *to++ = *reinterpret_cast<const Element*>(from);
            }
        }
    }
}

struct Tap {
    uint32_t first, second;
    uint32_t weight;  // peso de `second`, de 0 a 256
};

// Posiciones de origen para un eje, alineando los centros de los pixeles.
std::vector<Tap> MakeTaps(uint32_t from, uint32_t to) {
    std::vector<Tap> taps(to);
    for (uint32_t i = 0; i < to; ++i) {
        int64_t position = (int64_t(2 * i + 1) * from * 256) / (2 * int64_t(to)) - 128;
        position = std::clamp<int64_t>(position, 0, int64_t(from - 1) * 256);
        const uint32_t first = uint32_t(position / 256);
        taps[i] = {first, std::min(first + 1, from - 1), uint32_t(position % 256)};
    }
    return taps;
}

// Escalado bilineal de un plano a un rectangulo del destino.
template <int Bytes>
void ScalePlane(const uint8_t* src, uint32_t srcStride, uint32_t srcW, uint32_t srcH,
                uint8_t* dst, uint32_t dstStride, uint32_t dstW, uint32_t dstH) {
    const std::vector<Tap> columns = MakeTaps(srcW, dstW);
    const std::vector<Tap> rows = MakeTaps(srcH, dstH);
    for (uint32_t y = 0; y < dstH; ++y, dst += dstStride) {
        const uint8_t* top = src + size_t(rows[y].first) * srcStride;
        const uint8_t* bottom = src + size_t(rows[y].second) * srcStride;
        const uint32_t wy = rows[y].weight;
        uint8_t* out = dst;
        for (const Tap& c : columns) {
            for (int b = 0; b < Bytes; ++b) {
                const size_t a = size_t(c.first) * Bytes + b;
                const size_t z = size_t(c.second) * Bytes + b;
                const uint32_t upper = top[a] * (256 - c.weight) + top[z] * c.weight;
                const uint32_t lower = bottom[a] * (256 - c.weight) + bottom[z] * c.weight;
                *out++ = uint8_t((upper * (256 - wy) + lower * wy + 32768) >> 16);
            }
        }
    }
}

uint32_t NearestEven(double value, uint32_t limit) {
    const uint32_t even = uint32_t(value / 2.0 + 0.5) * 2;
    return std::clamp<uint32_t>(even, 2, limit);
}

// Fuente de 5x9: las dos primeras filas solo las usa la tilde de la ene.
struct Glyph {
    std::array<uint8_t, 9> rows;  // bit 4 = columna izquierda
};

constexpr Glyph kS{{0, 0, 0x0F, 0x10, 0x10, 0x0E, 0x01, 0x01, 0x1E}};
constexpr Glyph kI{{0, 0, 0x0E, 0x04, 0x04, 0x04, 0x04, 0x04, 0x0E}};
constexpr Glyph kN{{0, 0, 0x11, 0x19, 0x19, 0x15, 0x13, 0x13, 0x11}};
constexpr Glyph kSpace{{0, 0, 0, 0, 0, 0, 0, 0, 0}};
constexpr Glyph kE{{0, 0, 0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x1F}};
constexpr Glyph kEnye{{0x0D, 0x16, 0x11, 0x19, 0x19, 0x15, 0x13, 0x13, 0x11}};
constexpr Glyph kA{{0, 0, 0x0E, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11}};
constexpr Glyph kL{{0, 0, 0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x1F}};

constexpr std::array<Glyph, 9> kText{kS, kI, kN, kSpace, kS, kE, kEnye, kA, kL};
constexpr uint32_t kGlyphW = 5, kGlyphH = 9, kAdvance = 6;
constexpr uint32_t kTextW = uint32_t(kText.size()) * kAdvance - 1;

}  // namespace

void Transform(const Nv12View& src, Rotation r, bool mirror, Nv12Frame& out) {
    const bool swap = r == Rotation::R90 || r == Rotation::R270;
    Resize(out, swap ? src.height : src.width, swap ? src.width : src.height);
    uint8_t* y = out.data.data();
    uint8_t* uv = y + size_t(out.width) * out.height;
    TransformPlane<uint8_t>(src.y, src.stride, src.width, src.height, r, mirror, y);
    TransformPlane<uint16_t>(src.uv, src.stride, src.width / 2, src.height / 2, r, mirror, uv);
}

void FitInto(const Nv12View& src, uint32_t dstW, uint32_t dstH, Nv12Frame& out) {
    Resize(out, dstW, dstH);
    uint8_t* y = out.data.data();
    uint8_t* uv = y + size_t(dstW) * dstH;

    if (src.width == dstW && src.height == dstH) {
        for (uint32_t row = 0; row < dstH; ++row)
            std::memcpy(y + size_t(row) * dstW, src.y + size_t(row) * src.stride, dstW);
        for (uint32_t row = 0; row < dstH / 2; ++row)
            std::memcpy(uv + size_t(row) * dstW, src.uv + size_t(row) * src.stride, dstW);
        return;
    }

    std::memset(y, kBlackY, size_t(dstW) * dstH);
    std::memset(uv, kNeutralUv, size_t(dstW) * dstH / 2);
    if (src.width < 2 || src.height < 2) return;

    const double scale = std::min(double(dstW) / src.width, double(dstH) / src.height);
    const uint32_t width = NearestEven(src.width * scale, dstW);
    const uint32_t height = NearestEven(src.height * scale, dstH);
    const uint32_t left = (dstW - width) / 2 & ~1u;
    const uint32_t top = (dstH - height) / 2 & ~1u;

    ScalePlane<1>(src.y, src.stride, src.width, src.height,
                  y + size_t(top) * dstW + left, dstW, width, height);
    ScalePlane<2>(src.uv, src.stride, src.width / 2, src.height / 2,
                  uv + size_t(top / 2) * dstW + left, dstW, width / 2, height / 2);
}

void RenderPlaceholder(uint32_t w, uint32_t h, Nv12Frame& out) {
    Resize(out, w, h);
    uint8_t* y = out.data.data();
    std::memset(y, 32, size_t(w) * h);
    std::memset(y + size_t(w) * h, kNeutralUv, size_t(w) * h / 2);

    const uint32_t scale = std::min(w * 2 / 3 / kTextW, h / 2 / kGlyphH);
    if (scale == 0) {
        // Demasiado pequena para el texto: una franja clara en el centro.
        std::memset(y + size_t(h / 2) * w, 200, w);
        return;
    }
    const uint32_t left = (w - kTextW * scale) / 2;
    const uint32_t top = (h - kGlyphH * scale) / 2;
    for (uint32_t letter = 0; letter < kText.size(); ++letter) {
        for (uint32_t row = 0; row < kGlyphH; ++row) {
            for (uint32_t column = 0; column < kGlyphW; ++column) {
                if (!(kText[letter].rows[row] & (0x10 >> column))) continue;
                const uint32_t x = left + (letter * kAdvance + column) * scale;
                for (uint32_t line = 0; line < scale; ++line)
                    std::memset(y + size_t(top + row * scale + line) * w + x, 235, scale);
            }
        }
    }
}


void RenderTestPattern(uint32_t w, uint32_t h, uint32_t frameIndex, Nv12Frame& out) {
    // Blanco, amarillo, cian, verde, magenta, rojo, azul, negro (BT.601, rango de video).
    struct Color {
        uint8_t y, u, v;
    };
    constexpr Color kBars[8] = {{235, 128, 128}, {210, 16, 146},  {170, 166, 16}, {145, 54, 34},
                                {106, 202, 222}, {81, 90, 240},   {41, 240, 110}, {16, 128, 128}};
    Resize(out, w, h);
    uint8_t* y = out.data.data();
    uint8_t* uv = y + size_t(w) * h;
    const uint32_t shift = uint32_t((uint64_t(frameIndex) * 8) % w);
    for (uint32_t x = 0; x < w; ++x) {
        const Color& color = kBars[uint64_t((x + shift) % w) * 8 / w];
        y[x] = color.y;
        if (x % 2 == 0) {
            uv[x] = color.u;
            uv[x + 1] = color.v;
        }
    }
    for (uint32_t row = 1; row < h; ++row) std::memcpy(y + size_t(row) * w, y, w);
    for (uint32_t row = 1; row < h / 2; ++row) std::memcpy(uv + size_t(row) * w, uv, w);
}


void ConvertToBgra(const Nv12View& src, std::vector<uint32_t>& out) {
    out.resize(size_t(src.width) * src.height);
    uint32_t* pixel = out.data();
    auto channel = [](int value) { return uint32_t(std::clamp(value >> 8, 0, 255)); };
    for (uint32_t row = 0; row < src.height; ++row) {
        const uint8_t* y = src.y + size_t(row) * src.stride;
        const uint8_t* uv = src.uv + size_t(row / 2) * src.stride;
        for (uint32_t x = 0; x < src.width; ++x) {
            const int c = 298 * (y[x] - 16) + 128;
            const int d = uv[x & ~1u] - 128;
            const int e = uv[x | 1u] - 128;
            *pixel++ = 0xFF000000u | (channel(c + 409 * e) << 16) |
                       (channel(c - 100 * d - 208 * e) << 8) | channel(c + 516 * d);
        }
    }
}

}  // namespace wcu
