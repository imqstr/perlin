#include "client/features/mods/ModTiming.hpp"

#include <chrono>
#include <cstdint>
#include <iostream>
#include <limits>

int main() {
    using namespace std::chrono_literals;
    using perlin::mods::OverrideExpiry;
    using Clock = std::chrono::steady_clock;

    constexpr Clock::time_point start = Clock::time_point{} + 37s;
    static_assert(OverrideExpiry(start, std::numeric_limits<int32_t>::min()) == start + 50ms);
    static_assert(OverrideExpiry(start, 0) == start + 50ms);
    static_assert(OverrideExpiry(start, 1) == start + 50ms);
    static_assert(OverrideExpiry(start, 200) == start + 10s);
    static_assert(OverrideExpiry(start, std::numeric_limits<int32_t>::max()) == start + 10s);

    for (int32_t ticks = 1; ticks <= 200; ++ticks) {
        const auto expiry = OverrideExpiry(start, ticks);
        const auto expected = start + std::chrono::milliseconds(50 * ticks);
        if (expiry != expected || OverrideExpiry(start + 1s, ticks) != expected + 1s) {
            std::cerr << "Unexpected host deadline for " << ticks << " ticks\n";
            return 1;
        }
    }
}
