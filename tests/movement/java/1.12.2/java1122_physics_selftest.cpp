#include "../PlayerRig.hpp"
#include "world/movement/java/1.12.2/Physics.hpp"
#include "world/movement/java/1.12.2/Collision.hpp"
#include "world/movement/java/InteractionRules.hpp"
#include <gtest/gtest.h>
#include <cstdlib>
#include <map>
using namespace perlin::physics;
namespace {
    namespace old = perlin::physics::java189;
    namespace modern = perlin::physics::java1122;
    static const auto& rules = perlin::physics::interact::java1122Rules;

    struct Terrain final : World {
        std::map<std::array<int, 3>, uint16_t> blocks;
        uint16_t Raw(int x, int y, int z) const {
            auto it = blocks.find({x, y, z});
            return it == blocks.end() ? 0 : it->second;
        }
        BlockShape Query(int x, int y, int z) const override {
            return modern::Collision(Raw(x, y, z), x, y, z, [&](int a, int b, int c) {
                return Raw(a, b, c);
            });
        }
    };
}
TEST(Java1122Physics, SprintHasNoTimer) {
    bool sprint = true;
    int duration = 0, tap = 0;
    for (int i = 0; i < 800; ++i) {
        rig::sprint1122(sprint, duration, tap, false, true, 1, true, false, false, true, false, false);
        EXPECT_TRUE(sprint) << "1.12 sprint has no expiration timer";
        EXPECT_EQ(duration, 0);
    }
    EXPECT_TRUE(
        rig::sprint1122(sprint, duration, tap, false, true, 0, true, false, false, true, false, false))
        << "sprint ends when forward released";
    EXPECT_FALSE(sprint);
}

TEST(Java1122Physics, PosesNeedRoom) {
    Terrain world;
    rig::Walker s;
    s.x = s.z = .5;
    s.y = 10;
    EXPECT_TRUE(modern::ResizePose(s, world, true, false, false)) << "sneak pose";
    EXPECT_EQ(s.collisionHeight, 1.65f);
    EXPECT_EQ(modern::EyeHeight(s, true, false, false), 1.62f - .08f);
    world.blocks[{0, 11, 0}] = uint16_t((44 << 4) | 8);
    s.y = 9.8;
    s.hasBox = false;
    EXPECT_FALSE(modern::ResizePose(s, world, false, false, false)) << "cannot stand into a ceiling";
    EXPECT_EQ(s.collisionHeight, 1.65f);
    world.blocks.clear();
    EXPECT_TRUE(modern::ResizePose(s, world, false, false, true)) << "elytra pose";
    EXPECT_EQ(s.collisionHeight, .6f);
    EXPECT_EQ(modern::EyeHeight(s, false, false, true), .4f);
    EXPECT_TRUE(modern::ResizePose(s, world, false, false, false)) << "stand again";
    EXPECT_EQ(s.collisionHeight, 1.8f);
}

TEST(Java1122Physics, SlowMotionCutoffDependsOnTheVersion) {
    Terrain world;
    rig::Walker a;
    a.y = 100;
    a.vx = .004;
    rig::Walker b = a;
    rig::tick189(a, {}, world);
    rig::tick1122(b, {}, world, 0, false, 0);
    EXPECT_EQ(a.x, 0) << "version-specific velocity epsilon";
    EXPECT_GT(b.x, .0039);
}

TEST(Java1122Physics, AcceleratesWithTheStoredRadians) {
    const Terrain world;
    // Entity.moveRelative uses multiplication by the stored radians constant in 1.12.
    for (int angle = -36000; angle <= 36000; angle += 137) {
        rig::Walker rotated;
        rotated.yaw = float(angle) / 7;
        rig::accelerate1122(rotated, world, .98f, .4f, .1f);
        const float scale = .1f / std::max(1.f, std::sqrt(.98f * .98f + .4f * .4f));
        const float sn = old::JavaSin(rotated.yaw * .017453292f),
                    cs = old::JavaCos(rotated.yaw * .017453292f);
        EXPECT_EQ(rotated.vx, double(-(.4f * scale) * cs - (.98f * scale) * sn))
            << "1.12 yaw conversion and acceleration";
        EXPECT_EQ(rotated.vz, double((.98f * scale) * cs - (.4f * scale) * sn));
    }
}

TEST(Java1122Physics, LevitationReplacesGravity) {
    Terrain world;
    rig::Walker lev;
    lev.y = 100;
    lev.fallDistance = 4;
    rig::tick1122(lev, {}, world, 0, false, 1);
    EXPECT_NEAR(lev.vy, .01 * double(.98f), 1e-10) << "levitation gravity replacement";
    EXPECT_EQ(lev.fallDistance, 0) << "levitation clears fall distance";
}

TEST(Java1122Physics, GlidesWithTheElytra) {
    Terrain world;
    rig::Walker flight;
    flight.y = 100;
    flight.vz = 1;
    rig::tick1122(flight, {}, world, 0, true, 0);
    EXPECT_TRUE(flight.glides) << "level elytra travel";
    EXPECT_EQ(flight.collisionHeight, .6f);
    EXPECT_GT(flight.z, .98);
    EXPECT_LT(flight.vy, 0);
    EXPECT_GT(flight.vy, -.03);
}

TEST(Java1122Physics, AttachedRocketsBoost) {
    const Terrain world;
    rig::Walker boosted;
    boosted.glides = true;
    boosted.yaw = 0;
    rig::boost(boosted, world, 0, 1);
    EXPECT_NEAR(boosted.vz, .85, 1e-6) << "one attached rocket";
    EXPECT_LT(std::abs(boosted.vy), 1e-8);
    rig::boost(boosted, world, 0, 1);
    EXPECT_NEAR(boosted.vz, 1.275, 1e-6) << "two attached rocket ticks";
    const auto prevBoost = boosted.vz;
    boosted.glides = false;
    rig::boost(boosted, world, 0, 5);
    EXPECT_EQ(boosted.vz, prevBoost) << "no boost outside gliding";
}

TEST(Java1122Physics, NewBlockShapes) {
    const auto get = [](int, int, int) {
        return uint16_t(0);
    };
    EXPECT_EQ(old::LegacyCollision(60 << 4, 0, 0, 0, get).boxes[0].y1, 1) << "farmland version split";
    EXPECT_EQ(modern::Collision(60 << 4, 0, 0, 0, get).boxes[0].y1, .9375);
    EXPECT_EQ(modern::Collision(208 << 4, 0, 0, 0, get).boxes[0].y1, .9375) << "grass path";
    EXPECT_EQ(modern::Collision(205 << 4, 0, 0, 0, get).boxes[0].y1, .5) << "purpur slab";
    EXPECT_EQ(modern::Collision((205 << 4) | 8, 0, 0, 0, get).boxes[0].y0, .5) << "upper purpur slab";
    EXPECT_GT(modern::Collision(203 << 4, 0, 0, 0, get).boxes.size(), 1) << "purpur stair";
    EXPECT_EQ(modern::Collision((198 << 4) | 4, 0, 0, 0, get).boxes[0].x1, 1) << "horizontal end rod";
    EXPECT_TRUE(modern::Collision(217 << 4, 0, 0, 0, get).boxes.empty()) << "structure void not solid";
    EXPECT_EQ(modern::Collision(212 << 4, 0, 0, 0, get).friction, .98f) << "frosted ice friction";
}

TEST(Java1122Physics, UsingItems) {
    EXPECT_FALSE(rules.StartsUsing(276, 0, 20, false, false, false)) << "shield replaces sword blocking";
    EXPECT_TRUE(rules.StartsUsing(442, 0, 20, false, false, false));
    EXPECT_TRUE(rules.StartsUsing(432, 0, 20, false, false, false)) << "chorus fruit at full hunger";
    EXPECT_FALSE(rules.StartsUsing(261, 0, 20, false, false, false)) << "bow needs arrows";
    EXPECT_TRUE(rules.StartsUsing(261, 0, 20, false, false, true));
    EXPECT_TRUE(rules.ThrowsOnClient(438, 0, false)) << "splash potion stack consumption";
    EXPECT_FALSE(rules.ThrowsOnClient(438, 0, true));
    EXPECT_TRUE(rules.AirUseSucceeds(401, true)) << "elytra rocket use";
    EXPECT_FALSE(rules.AirUseSucceeds(401, false));
}

TEST(Java1122Physics, BedsBounce) {
    Terrain world;
    const auto get = [](int, int, int) {
        return uint16_t(0);
    };
    EXPECT_TRUE(modern::Collision(26 << 4, 0, 0, 0, get).javaBedBounce) << "versioned bed bounce";
    EXPECT_FALSE(old::LegacyCollision(26 << 4, 0, 0, 0, get).javaBedBounce);
    world.blocks.clear();
    world.blocks[{0, 0, 0}] = 26 << 4;
    rig::Walker bounce;
    bounce.x = bounce.z = .5;
    bounce.y = 1;
    bounce.vy = -1;
    rig::move189(bounce, world, 0, -1, 0, false, false);
    EXPECT_TRUE(bounce.onGround) << "bed impact bounces";
    EXPECT_NEAR(bounce.vy, double(.66f), 1e-9);
    rig::Walker crouched;
    crouched.x = crouched.z = .5;
    crouched.y = 1;
    crouched.vy = -1;
    rig::move189(crouched, world, 0, -1, 0, true, false);
    EXPECT_TRUE(crouched.onGround) << "sneaking suppresses bed bounce";
    EXPECT_EQ(crouched.vy, 0);
}

TEST(Java1122Physics, LaddersAndTrapdoors) {
    Terrain world;
    const auto get = [](int, int, int) {
        return uint16_t(0);
    };
    for (int face = 2; face <= 5; ++face) {
        auto ladder = modern::Collision(uint16_t((65 << 4) | face), 0, 0, 0, get);
        const auto box = ladder.boxes.at(0);
        EXPECT_TRUE(ladder.climbable) << "ladder thickness";
        EXPECT_EQ((face < 4 ? box.z1 - box.z0 : box.x1 - box.x0), .1875);
        world.blocks.clear();
        world.blocks[{0, 0, 0}] = uint16_t((65 << 4) | face);
        world.blocks[{0, 1, 0}] = uint16_t((96 << 4) | 4 | (face - 2));
        EXPECT_TRUE(world.Query(0, 1, 0).climbable) << "matching open trapdoor";
        world.blocks[{0, 1, 0}] = uint16_t((96 << 4) | (face - 2));
        EXPECT_FALSE(world.Query(0, 1, 0).climbable) << "closed trapdoor";
    }
}

TEST(Java1122Physics, PanesAndChorusConnect) {
    Terrain world;
    world.blocks.clear();
    world.blocks[{0, 0, 0}] = 102 << 4;
    EXPECT_EQ(world.Query(0, 0, 0).boxes.size(), 1) << "isolated pane center";
    world.blocks[{1, 0, 0}] = 251 << 4;
    EXPECT_EQ(world.Query(0, 0, 0).boxes.size(), 2) << "pane connects to concrete";
    world.blocks.clear();
    world.blocks[{0, 0, 0}] = 199 << 4;
    EXPECT_EQ(world.Query(0, 0, 0).boxes.size(), 1) << "isolated chorus center";
    world.blocks[{0, -1, 0}] = 121 << 4;
    world.blocks[{1, 0, 0}] = 200 << 4;
    EXPECT_EQ(world.Query(0, 0, 0).boxes.size(), 3) << "chorus bottom and flower branches";
}

TEST(Java1122Physics, NewBlockRules) {
    const auto get = [](int, int, int) {
        return uint16_t(0);
    };
    EXPECT_TRUE(modern::Collision(251 << 4, 0, 0, 0, get).javaNormalCube) << "concrete normal cube";
    EXPECT_FALSE(modern::Collision(218 << 4, 0, 0, 0, get).javaNormalCube) << "observer not normal cube";
    EXPECT_EQ(rules.block(251).mining->hardness, 1.8f) << "modern hardness";
    EXPECT_EQ(rules.block(255).mining->hardness, -1);
    EXPECT_EQ(rules.block(208).mining->tool, perlin::physics::interact::MiningTool::Shovel)
        << "path mining tool";
}

TEST(Java1122Physics, PlacesNewBlocks) {
    for (int face = 0; face < 6; ++face) {
        EXPECT_EQ(rules.PlacedState(198, 0, face, .25f, 0, 0), uint16_t((198 << 4) | face))
            << "end rod facing";
        EXPECT_EQ(rules.PlacedState(198, 0, face, .25f, 0, uint16_t((198 << 4) | face)),
                  uint16_t((198 << 4) | (face ^ 1)))
            << "end rod flips";
        EXPECT_EQ(rules.PlacedState(216, 0, face, .25f, 0, 0), uint16_t((216 << 4) | (face < 2   ? 0
                                                                                      : face < 4 ? 8
                                                                                                 : 4)))
            << "bone axis";
    }
    EXPECT_EQ(rules.PlacedState(205, 0, 2, .75f, 0, 0), uint16_t((205 << 4) | 8)) << "purpur upper slab";
    EXPECT_EQ(rules.PlacedState(251, 13, 1, .5f, 0, 0), uint16_t((251 << 4) | 13)) << "concrete color";
    EXPECT_FALSE(rules.PlacedState(218, 0, 1, .5f, 0, 0)) << "observer waits for server";
}

TEST(Java1122Physics, BoatBox) {
    auto boat = old::SolidEntityBox("minecraft:boat", 0, 0, 0, true);
    ASSERT_TRUE(boat) << "modern boat box";
    EXPECT_EQ(boat->x1 - boat->x0, 1.375);
    EXPECT_EQ(boat->y1, .5625);
}
