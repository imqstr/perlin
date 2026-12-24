#include "client/systems/renderer/gpu/pack/PackShadowPolicy.hpp"

#include <gtest/gtest.h>

using namespace perlin::gpu;

TEST(PackShadowPolicy, FollowsItsLimit) {
    for (int limit : {0, 64, 512, 1024, 4096, 8192}) {
        for (int interval = 0; interval <= 5; ++interval) {
            for (bool cache : {false, true}) {
                const auto data = ChoosePackShadowPolicy(4096, limit, interval, cache, true);
                ASSERT_EQ(data.resolution, 4096);
                ASSERT_EQ(data.interval, 1);
                ASSERT_FALSE(data.cache);
                ASSERT_TRUE(data.programmable);
                const auto plain = ChoosePackShadowPolicy(4096, limit, interval, cache, false);
                const int expected = limit >= 128 && limit < 4096 ? limit : 4096;
                ASSERT_EQ(plain.resolution, expected);
                ASSERT_EQ(plain.interval, std::clamp(interval, 1, 4));
                ASSERT_EQ(plain.cache, cache);
                ASSERT_FALSE(plain.programmable);
            }
        }
    }
}
