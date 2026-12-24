#include "client/systems/actor/ProjectileMotion.hpp"
#include "world/movement/PlayerPhysics.hpp"
#include <gtest/gtest.h>
#include <cmath>
using namespace perlin::entity::motion;
using Vec = glm::dvec3;
TEST(ProjectileMotion, KnowsTheProfiles) {
    const auto arrow = *Profile("minecraft:arrow"), pearl = *Profile("minecraft:ender_pearl"),
               trident = *Profile("minecraft:thrown_trident"), spit = *Profile("minecraft:llama_spit");
    EXPECT_NEAR(arrow.gravity, .05, 1e-9);
    EXPECT_NEAR(pearl.gravity, .025, 1e-9);
    EXPECT_NEAR(pearl.airDrag, 1, 1e-9);
    EXPECT_NEAR(trident.gravity, .10, 1e-9);
    EXPECT_NEAR(trident.liquidDrag, .99, 1e-9);
    EXPECT_NEAR(spit.gravity, .06, 1e-9);
    EXPECT_NEAR(Profile("minecraft:xp_bottle")->gravity, .05, 1e-9);
    EXPECT_NEAR(Profile("minecraft:wind_charge_projectile")->gravity, 0, 1e-9);
    EXPECT_FALSE(Profile("minecraft:tnt"));
    EXPECT_FALSE(Profile("minecraft:player"));
}

TEST(ProjectileMotion, InvertsBedrockMotion) {
    const auto arrow = *Profile("minecraft:arrow"), pearl = *Profile("minecraft:ender_pearl"),
               trident = *Profile("minecraft:thrown_trident"), spit = *Profile("minecraft:llama_spit");
    for (const auto profile : {arrow, pearl, trident, spit})
        for (const bool wet : {false, true}) {
            for (int ticks = 1; ticks <= 10; ++ticks) {
                Vec vel{1.5, .8, -.4}, delta{};
                for (int i = 0; i < ticks; ++i) {
                    delta = delta + vel;
                    vel = AdvanceVelocity(vel, profile, wet, false);
                }
                Vec recovered = EndVelocity(delta, ticks, profile, wet ? ~0u : 0u);
                EXPECT_LT(glm::length(vel - recovered), 1e-6);
            }
        }
}

TEST(ProjectileMotion, InvertsJavaMotion) {
    const auto javaPearl = *Profile("minecraft:ender_pearl", true);
    const auto javaBottle = *Profile("minecraft:xp_bottle", true);
    const auto javaPotion = *Profile("minecraft:splash_potion", true);
    EXPECT_NEAR(javaPearl.gravity, .03f, 1e-9);
    EXPECT_NEAR(javaPearl.airDrag, .99f, 1e-9);
    EXPECT_NEAR(javaPearl.liquidDrag, .8f, 1e-9);
    EXPECT_NEAR(javaBottle.gravity, .07f, 1e-9);
    EXPECT_NEAR(javaPotion.gravity, .05f, 1e-9);
    for (const auto profile : {javaPearl, javaBottle, javaPotion, *Profile("minecraft:arrow", true)})
        for (bool wet : {false, true}) {
            Vec v{.7, .2, -.3}, delta{};
            for (int i = 0; i < 8; ++i) {
                delta = delta + v;
                v = AdvanceVelocity(v, profile, wet, true);
            }
            const auto reconstructed = EndVelocity(delta, 8, profile, wet ? ~0u : 0u);
            EXPECT_NEAR(v.x, reconstructed.x, 1e-9);
            EXPECT_NEAR(v.y, reconstructed.y, 1e-9);
            EXPECT_NEAR(v.z, reconstructed.z, 1e-9);
        }
}

TEST(ProjectileMotion, SweepsStopAtThinWalls) {
    // A fast projectile can't jump past a one-eighth-block-wide obstacle.
    auto wall = [](Vec p) {
        return p.x >= 1.0 && p.x <= 1.125;
    };
    EXPECT_NEAR(SweepFraction(Vec{0, 0, 0}, Vec{3.15, 0, 0}, wall) * 3.15, 1.0, 0.0001);
}

TEST(ProjectileMotion, TntLandsWithoutTunnelling) {
    // TNT lands on a floor or slab without tunnelling into or through it.
    for (double floor : {0.0, 0.5, 1.0}) {
        auto ground = [=](Vec p) {
            return p.y < floor;
        };
        double f = SweepFraction(Vec{0, 4, 0}, Vec{0, -9, 0}, ground);
        EXPECT_GE(4 - 9 * f, floor);
        EXPECT_NEAR(4 - 9 * f, floor, 0.0001);
    }
    for (double floor : {0.0, 0.5, 1.0, 1.5}) {
        for (double overlap : {0.01, 0.51, 0.97}) {
            Vec p{0.5, floor - overlap, 0.5};
            EXPECT_TRUE(ResolveSupportOverlap(p, [=](Vec at) {
                return at.y < floor;
            }));
            EXPECT_GE(p.y, floor);
            EXPECT_NEAR(p.y, floor, 0.00001);
        }
    }
}

TEST(ProjectileMotion, ResolvesSupportOverlap) {
    Vec tight{0.5, 0.97, 0.5};
    EXPECT_TRUE(ResolveSupportOverlap(tight, [](Vec p) {
        return p.y < 1 || p.y + 0.98 > 2;
    }));
    EXPECT_GE(tight.y, 1);
    EXPECT_NEAR(tight.y, 1, 1e-5);
    // No collision-free interval within the repair bound: do not jump upward.
    Vec blocked{0.5, -2.0, 0.5};
    EXPECT_FALSE(ResolveSupportOverlap(blocked, [](Vec) {
        return true;
    }));
    EXPECT_EQ(blocked.y, -2.0);
    for (float scale : {1.0f, 1.1f, 1.3f})
        EXPECT_NEAR(BlockCentreAboveFeet(scale) - scale * .5, 0, 1e-9);
}

TEST(ProjectileMotion, ReconstructsAMixedInterval) {
    const auto arrow = *Profile("minecraft:arrow"), pearl = *Profile("minecraft:ender_pearl"),
               trident = *Profile("minecraft:thrown_trident"), spit = *Profile("minecraft:llama_spit");
    for (const auto profile : {arrow, pearl, trident, spit})
        for (const bool wet : {false, true}) {
            for (int ticks = 1; ticks <= 10; ++ticks) {
                Vec vel{1.5, .8, -.4}, delta{};
                for (int i = 0; i < ticks; ++i) {
                    delta = delta + vel;
                    vel = AdvanceVelocity(vel, profile, wet, false);
                }
                Vec recovered = EndVelocity(delta, ticks, profile, wet ? ~0u : 0u);
                EXPECT_LT(glm::length(vel - recovered), 1e-6);
            }
        }
    // A mixed interval cannot be inverted with the last drag applied to every step.
    const Vec delta{1.0 + 0.99 + 0.594, -0.05 - 0.08, 0.0};
    const auto mixed = EndVelocity(delta, 3, arrow, 0b010);
    EXPECT_NEAR(mixed.x, 0.58806, 1e-9);
    EXPECT_NEAR(mixed.y, -0.1292, 1e-9);
}

TEST(ProjectileMotion, FireballsSlowDownInWater) {
    const auto dragon = *Profile("minecraft:dragon_fireball");
    EXPECT_EQ(AdvanceVelocity({1, 0, 0}, dragon, true, false).x, 0.6f);
    EXPECT_EQ(AdvanceVelocity({1, 0, 0}, *Profile("minecraft:fireball"), true, false).x, 1);
    EXPECT_EQ(AdvanceVelocity({1, 0, 0}, *Profile("minecraft:small_fireball"), true, false).x, 1);
}

TEST(ProjectileMotion, TracesTerrain) {
    // Air, a wet edge at negative coordinates and a lava cell.
    Terrain terrain{{}, [](int x, int y, int z) {
                        perlin::physics::BlockShape shape;
                        if (y == 0 && z == 0)
                            shape.fluid = x == -1 ? 1 : x == 1 ? 2 : 0;
                        if (x == -2 && y == 0 && z == 0)
                            shape.boxes.push_back({0, 0, 0, 1, 1, 1});
                        if (x == 2 && y == 0 && z == 0)
                            shape.boxes.push_back({0, 0, 0, 0.125, 1.5, 1});
                        return shape;
                    }};
    EXPECT_TRUE(terrain.InWater({0.1, 0.5, 0.5}, 0.125, 0.25));
    EXPECT_FALSE(terrain.InWater({0.125, 0.5, 0.5}, 0.125, 0.25));
    EXPECT_FALSE(terrain.InWater({1.5, 0.5, 0.5}, 0.125, 0.25));
    EXPECT_FALSE(terrain.InWater({-0.5, 0.9, 0.5}, 0.125, 0.25));
    EXPECT_EQ(terrain.Trace({0, 1.25, 0.5}, {4, 0, 0}), 0.5);
    EXPECT_FALSE(terrain.Trace({2, 1.25, 0.5}, {-1, 0, 0}));
    EXPECT_FALSE(terrain.Trace({0, 1.5, 0.5}, {4, 0, 0}));
    EXPECT_EQ(terrain.Trace({0, 0.5, 0.5}, {-1, 0, 0}), 1.0);
    EXPECT_FALSE(terrain.Trace({-1, 0.5, 0.5}, {1, 0, 0}));
    EXPECT_FALSE(terrain.Trace({-1.5, 0.5, 0.5}, {}));
    EXPECT_GE(kMaxPredictionTicks, 8);
}
