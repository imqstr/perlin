#pragma once
#include <cstdint>
#include <limits>
namespace perlin::ui::engine {
    inline constexpr std::int64_t saturatedLayerSum(std::int64_t a, std::int64_t b) {
        constexpr auto max = std::numeric_limits<std::int64_t>::max(), min = std::numeric_limits<std::int64_t>::min();
        if (b > 0 && a > max - b) return max;
        if (b < 0 && a < min - b) return min;
        return a + b;
    }

} // namespace perlin::ui::engine
