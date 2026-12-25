#include "client/systems/entity/ItemTumble.hpp"

#include <gtest/gtest.h>
#include <cmath>

using namespace perlin::entity;

TEST(ItemTumble, NeverJumpsWhenTheItemLands) {
    const ItemPhysics physics;
    ItemTumble tumble;
    constexpr double frame = 1.0 / 240;
    constexpr float widestSway = 25.0f / 0.12f / 240 + 1e-3f;
    double time = 1000; // an old item, whose age must not multiply its new speed
    for (int i = 0; i < 960; ++i, time += frame) {
        const ItemTumble before = tumble;
        const bool airborne = i < 480;
        const float speed = i < 480 ? 0.3f : i < 600 ? 0.1f : 0.0f;
        tumble.advance(physics, speed, airborne, time);
        EXPECT_GE(tumble.spin, before.spin);
        EXPECT_LE(tumble.spin - before.spin, physics.spinSpeed * 0.0043f) << i;
        EXPECT_LE(std::abs(tumble.sway - before.sway), widestSway) << i;
    }
    EXPECT_GT(tumble.spin, 10.0f);
    EXPECT_EQ(tumble.sway, 0.0f) << "an item at rest lies still";
}

TEST(ItemTumble, SpinsTheSameAtEveryFrameRate) {
    const auto spin = [](int rate) {
        ItemTumble tumble;
        for (int i = 0; i <= 2 * rate; ++i) {
            tumble.advance({}, 0.0f, true, static_cast<double>(i) / rate);
        }
        return tumble.spin;
    };
    EXPECT_NEAR(spin(30), spin(240), 1e-2f);
}

TEST(ItemTumble, HoldsStillWhenPaused) {
    ItemTumble tumble;
    tumble.advance({}, 0.0f, true, 5.0);
    tumble.advance({}, 0.0f, true, 5.1);
    const float spin = tumble.spin;
    tumble.advance({}, 0.0f, true, tumble.at);
    EXPECT_EQ(tumble.spin, spin);
}
