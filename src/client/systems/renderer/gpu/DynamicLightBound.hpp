#pragma once

#include <algorithm>
#include <cmath>

namespace perlin::gpu {
    // A light can only reach points within |centre| + level of the eye.
    // Pad for float dot products on the GPU. Zero disables the shortcut for
    // malformed inputs, older uniforms and single lights.
    inline float DynamicLightRadiusSquared(const float (&lights)[8][4], int count) noexcept {
        if (count < 2)
            return 0;
        double radius = 0;
        for (int i = 0; i < std::min(count, 8); ++i) {
            const auto& l = lights[i];
            const double x = l[0], y = l[1], z = l[2];
            const double reach = std::sqrt(x * x + y * y + z * z) + l[3];
            if (!std::isfinite(reach) || reach > 1.e12)
                return 0;
            radius = std::max(radius, reach);
        }
        radius = radius * 1.00001 + 0.001;
        return static_cast<float>(radius * radius);
    }

    // The attenuation in every terrain shader is nonnegative. A light cannot
    // contribute more than its source level, even at the source position.
    inline float DynamicLightUpperBytes(const float (&lights)[8][4], int count) noexcept {
        float level = 0.0f;
        for (int i = 0; i < std::clamp(count, 0, 8); ++i) {
            if (!std::isfinite(lights[i][3]))
                return 240.0f;
            level = std::max(level, lights[i][3]);
        }
        return std::min(level, 15.0f) * 16.0f;
    }
}
