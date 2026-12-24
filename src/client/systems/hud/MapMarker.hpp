#pragma once

#include <cstdint>

namespace perlin {
    struct MapMarker {
        int8_t x = 0, y = 0;
        uint8_t icon = 0, rotation = 0;
        uint32_t colorAbgr = 0xFFFFFFFFu;
    };
}
