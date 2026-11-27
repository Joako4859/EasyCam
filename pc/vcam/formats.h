// Formatos que la camara virtual ofrece a las aplicaciones.
#pragma once
#include <cstdint>
#include <vector>

#include "common/framebus.h"

namespace wcu {

struct VideoFormat {
    uint32_t width, height, fps;
};

// El primero (1920x1080 a 30) es el formato por defecto.
std::vector<VideoFormat> ListFormats(BusLimits limits);

}  // namespace wcu
