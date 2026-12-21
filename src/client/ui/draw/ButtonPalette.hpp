#pragma once

#include <cstdint>

namespace perlin::ui::draw::button {
    // Logical pixels from the three cool-charcoal button states.
    inline constexpr uint32_t border = 0x090a0e;
    inline constexpr uint32_t rim = 0x555b65;
    inline constexpr uint32_t face = 0x282c33;
    inline constexpr uint32_t shadow = 0x151821;
    inline constexpr uint32_t hoverRim = 0x727984;
    inline constexpr uint32_t hoverFace = 0x3e434b;
    inline constexpr uint32_t hoverShadow = 0x242832;
    inline constexpr uint32_t disabledRim = 0x343943;
    inline constexpr uint32_t disabledFace = 0x1d2027;
}
