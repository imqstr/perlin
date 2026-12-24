#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace perlin {
    inline constexpr uint8_t kGrassMaskAlphaThreshold = 128;

    // A grass side is drawn as an opaque base face plus the biome-tinted grass mask on a quad raised slightly
    // off the face. Seen at an angle, the raised mask uncovers a thin strip of the base along the mask's edges.
    // The base's grass texels therefore take the default grass color, as Java's side texture does, instead of
    // keeping the untinted grey mask artwork. `rgba` holds the base tile with the mask in its alpha channel;
    // every texel comes out opaque.
    inline void TintGrassSideBase(std::span<uint8_t> rgba, const std::array<float, 3>& grass) {
        for (size_t i = 0; i + 3 < rgba.size(); i += 4) {
            if (rgba[i + 3] >= kGrassMaskAlphaThreshold)
                for (size_t c = 0; c < 3; ++c)
                    rgba[i + c] = static_cast<uint8_t>(static_cast<float>(rgba[i + c]) * grass[c] + 0.5f);
            rgba[i + 3] = 255;
        }
    }
}
