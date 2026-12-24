#include "client/systems/renderer/gpu/passes/MenuBlurKernel.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <limits>
#include <random>

using perlin::gpu::BuildMenuBlurKernel;

int main() {
    std::mt19937 rng(8675309);
    std::uniform_real_distribution<float> value(0, 1), randomRadius(0.011f, 32.0f);
    constexpr std::array<double, 5> weights{.2270270270, .1945945946, .1216216216, .0540540541, .0162162162};
    unsigned accepted = 0;
    double worst = 0;
    for (int i = 0; i < 40000; ++i) {
        std::array<float, 33> pixels{};
        for (auto& pixel : pixels)
            pixel = value(rng);
        const float radius = i < 32 ? static_cast<float>(i + 1) : randomRadius(rng);
        const auto kernel = BuildMenuBlurKernel(radius);
        if (!kernel.pairs)
            continue;
        ++accepted;
        const int position = static_cast<int>(rng() % pixels.size());
        auto sample = [&](double coordinate) {
            const int left = static_cast<int>(std::floor(coordinate));
            const double fraction = coordinate - left;
            return (1 - fraction) * pixels[std::clamp(left, 0, 32)] +
                   fraction * pixels[std::clamp(left + 1, 0, 32)];
        };
        double reference = weights[0] * sample(position);
        double folded = kernel.weights[0] * sample(position);
        for (unsigned tap = 1; tap <= 4; ++tap) {
            const double offset = static_cast<double>(radius) * tap / 4;
            reference += weights[tap] * (sample(position + offset) + sample(position - offset));
        }
        for (unsigned tap = 1; tap <= kernel.pairs; ++tap) {
            const double offset = kernel.offsets[tap];
            folded += kernel.weights[tap] * (sample(position + offset) + sample(position - offset));
        }
        worst = std::max(worst, std::abs(reference - folded));
        if (std::abs(reference - folded) > 2e-6)
            return 1;
    }
    if (!accepted || BuildMenuBlurKernel(40).pairs || BuildMenuBlurKernel(0).pairs ||
        BuildMenuBlurKernel(0.01f).pairs || BuildMenuBlurKernel(-1).pairs ||
        BuildMenuBlurKernel(std::numeric_limits<float>::quiet_NaN()).pairs ||
        BuildMenuBlurKernel(std::numeric_limits<float>::infinity()).pairs)
        return 2;
    std::printf("%u accepted blur kernels, max error %.9g\n", accepted, worst);
    for (float radius : {2.0f, 4.0f, 6.0f, 8.0f, 12.0f, 16.0f}) {
        const auto kernel = BuildMenuBlurKernel(radius);
        std::printf("radius %.0f: %u samples\n", radius, kernel.pairs ? 2 * kernel.pairs + 1 : 9);
    }
}
