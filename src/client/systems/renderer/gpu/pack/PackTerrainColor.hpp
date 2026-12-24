#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace perlin::gpu {
    // Terrain vertex RGB already includes AO and directional shade. Recover
    // only the terms the pack expects to compute itself. Preserve alpha unless
    // the pack explicitly requests the Iris separate-AO convention.
    inline uint32_t PackTerrainColor(uint32_t rgba, uint32_t normal, float tangent, bool oldLighting,
                                     bool separateAo) {
        const float ao = std::clamp((tangent - std::floor(tangent)) * 16.0f, 0.0f, 1.0f);
        const uint32_t shadeByte = normal >> 24;
        // Legacy/synthetic vertices without a packed shade are already unshaded.
        const float shade = shadeByte ? float(shadeByte) / 255.0f : 1.0f;
        const float divisor = (oldLighting ? 1.0f : shade) * (separateAo ? ao : 1.0f);
        const float inv = divisor > 0.0001f ? 1.0f / divisor : 0.0f;
        uint32_t out = separateAo ? (static_cast<uint32_t>(ao * 255.0f + 0.5f) << 24) : (rgba & 0xFF000000u);
        for (unsigned ch = 0; ch < 3; ++ch) {
            const float c = float((rgba >> (ch * 8)) & 255u);
            const uint32_t value = static_cast<uint32_t>(std::clamp(c * inv, 0.0f, 255.0f) + 0.5f);
            out |= value << (ch * 8);
        }
        return out;
    }
}
