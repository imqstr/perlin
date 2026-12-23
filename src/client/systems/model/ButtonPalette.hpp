#pragma once

#include <cstdint>

namespace perlin::ui::draw::button {
    // Logical pixels from the three cool-charcoal button states.
    inline constexpr uint32_t border = 0x08090b;
    inline constexpr uint32_t rim = 0x505359;
    inline constexpr uint32_t face = 0x232529;
    inline constexpr uint32_t shadow = 0x121316;
    inline constexpr uint32_t pressedRim = 0x454951;
    inline constexpr uint32_t pressedFace = 0x17191d;
    inline constexpr uint32_t hoverRim = 0x6c7076;
    inline constexpr uint32_t hoverFace = 0x383b40;
    inline constexpr uint32_t hoverShadow = 0x202226;
    inline constexpr uint32_t disabledRim = 0x323439;
    inline constexpr uint32_t disabledFace = 0x191b1e;
}
