#include "vcam/formats.h"

namespace wcu {

std::vector<VideoFormat> ListFormats(BusLimits limits) {
    struct Size {
        uint32_t width, height;
        bool always;
    };
    constexpr Size kSizes[] = {{1920, 1080, true},
                               {1280, 720, true},
                               {640, 480, true},
                               {2560, 1440, false},
                               {3840, 2160, false}};
    std::vector<VideoFormat> formats;
    for (uint32_t fps : {30u, 60u}) {
        if (fps == 60 && limits.maxFps < 60) continue;
        for (const Size& size : kSizes) {
            if (size.always || (limits.maxWidth >= size.width && limits.maxHeight >= size.height))
                formats.push_back({size.width, size.height, fps});
        }
    }
    return formats;
}

}  // namespace wcu
