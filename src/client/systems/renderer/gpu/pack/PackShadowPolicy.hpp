#pragma once
#include <algorithm>

namespace perlin::gpu {
    struct PackShadowPolicy {
        int resolution;
        int interval;
        bool cache;
        bool programmable;
    };

    // Geometry/compute shadow programs may use the attachments as spatial data
    // stores rather than ordinary depth maps. Their resolution and contents
    // are part of the shader ABI, not a quality setting.
    inline PackShadowPolicy ChoosePackShadowPolicy(int resolution, int limit, int interval, bool cache,
                                                   bool programmable) {
        if (programmable)
            return {resolution, 1, false, true};
        return {limit >= 128 ? std::min(resolution, limit) : resolution, std::clamp(interval, 1, 4), cache,
                false};
    }
}
