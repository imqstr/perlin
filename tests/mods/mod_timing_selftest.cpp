#include "client/features/mods/ModTiming.hpp"

#include <gtest/gtest.h>
#include <chrono>
#include <cstdint>
#include <limits>

TEST(ModTiming, OverridesExpire) {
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
        ASSERT_EQ(expiry, expected) << "Unexpected host deadline for " << ticks << " ticks";
        ASSERT_EQ(OverrideExpiry(start + 1s, ticks), expected + 1s)
            << "Unexpected host deadline for " << ticks;
    }
}
