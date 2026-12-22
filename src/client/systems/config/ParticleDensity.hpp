#pragma once
#include <algorithm>
#include <array>
#include <cstddef>

namespace perlin::particle {
    using Rates = std::array<int, 16>;
    constexpr Rates NormalRates() {
        Rates rates{};
        rates.fill(100);
        return rates;
    }
    // Carry incomplete particles between bursts, including single-particle events.
    struct Density {
        int percent = 100;
        int remainder = 0;
        int Emit(int count = 1) {
            if (percent == 100)
                return count;
            if (!percent)
                return 0;
            const int units = count * percent + remainder;
            remainder = units % 100;
            return units / 100;
        }
    };
}
