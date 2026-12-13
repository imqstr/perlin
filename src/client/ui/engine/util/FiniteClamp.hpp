#pragma once
#include <algorithm>
#include <cmath>
namespace perlin::ui::engine {
    [[nodiscard]] inline float finiteClamp(float value, float fallback, float low, float high) {
        return std::isfinite(value) ? std::clamp(value, low, high) : fallback;
    }
} // namespace perlin::ui::engine
