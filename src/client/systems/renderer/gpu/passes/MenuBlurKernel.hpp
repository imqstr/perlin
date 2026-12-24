#pragma once
#include <array>
#include <cmath>
#include <cstdint>

namespace perlin::gpu {
    struct MenuBlurKernel {
        // Center weight plus up to three positive/negative symmetric pairs.
        // Offsets are in source pixels. pairs == 0 selects original nine taps.
        std::array<float, 4> offsets{};
        std::array<float, 4> weights{};
        uint32_t pairs = 0;
    };

    inline MenuBlurKernel BuildMenuBlurKernel(float radius) noexcept {
        constexpr unsigned maxRadius = 32;
        if (!std::isfinite(radius) || radius <= 0.01f || radius > maxRadius)
            return {};

        // Match the nine-tap fallback in post.slang, folding adjacent texels into a linear sample.
        constexpr std::array<double, 5> weights{0.2270270270, 0.1945945946, 0.1216216216, 0.0540540541,
                                                0.0162162162};
        // Include the center and the upper neighbor of the furthest tap.
        std::array<double, maxRadius + 2> pixels{};
        pixels[0] = weights[0];
        const double step = static_cast<double>(radius) * 0.25;
        for (unsigned tap = 1; tap < weights.size(); ++tap) {
            const double offset = tap * step;
            const auto left = static_cast<unsigned>(offset);
            const double fraction = offset - left;
            // Both symmetric taps contribute to the center within one texel.
            pixels[left] += weights[tap] * (1.0 - fraction) * (left == 0 ? 2.0 : 1.0);
            pixels[left + 1] += weights[tap] * fraction;
        }

        MenuBlurKernel kernel;
        kernel.weights[0] = static_cast<float>(pixels[0]);
        for (unsigned left = 1; left <= maxRadius;) {
            if (pixels[left] == 0.0) {
                ++left;
                continue;
            }
            if (kernel.pairs == kernel.offsets.size() - 1)
                return {}; // Four pairs would cost as many samples as the fallback.
            const double rightWeight = pixels[left + 1];
            const double combined = pixels[left] + rightWeight;
            const unsigned pair = ++kernel.pairs;
            kernel.weights[pair] = static_cast<float>(combined);
            kernel.offsets[pair] = static_cast<float>(left + rightWeight / combined);
            left += 2;
        }
        return kernel;
    }
}
