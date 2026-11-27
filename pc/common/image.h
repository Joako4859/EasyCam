// Operaciones sobre imagenes NV12. Las dimensiones son siempre pares.
#pragma once
#include <cstdint>
#include <vector>

#include "common/framebus.h"

namespace wcu {

enum class Rotation { R0, R90, R180, R270 };

// Rota en sentido horario y despues refleja de izquierda a derecha.
void Transform(const Nv12View& src, Rotation r, bool mirror, Nv12Frame& out);

// Escala a dstW x dstH conservando la proporcion; las bandas quedan negras.
void FitInto(const Nv12View& src, uint32_t dstW, uint32_t dstH, Nv12Frame& out);

// Imagen fija con el texto "SIN SEÑAL".
void RenderPlaceholder(uint32_t w, uint32_t h, Nv12Frame& out);

// Convierte a pixeles BGRA (BT.601, rango de video) para dibujar en la ventana.
void ConvertToBgra(const Nv12View& src, std::vector<uint32_t>& out);

// Barras verticales que se desplazan con cada fotograma, para probar la camara.
void RenderTestPattern(uint32_t w, uint32_t h, uint32_t frameIndex, Nv12Frame& out);

}  // namespace wcu
