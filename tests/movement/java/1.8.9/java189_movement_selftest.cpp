#include "world/movement/java/1.8.9/Collision.hpp"
#include "world/movement/java/1.8.9/Physics.hpp"
#include "world/movement/java/1.8.9/Selection.hpp"
#include "world/movement/java/1.12.2/Collision.hpp"
#include "world/movement/java/1.20.1/Physics.hpp"
#include "world/movement/java/1.20.1/Pistons.hpp"
#include "network/java/JavaMovement.hpp"
#include <gtest/gtest.h>
#include "../PlayerRig.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdlib>
#include <map>
#include <limits>

using namespace perlin::physics;
using namespace perlin::physics::java189;
using namespace perlin::java;
using perlin::movement::JavaStuckInBlock;
using perlin::movement::JavaVehicle;
using perlin::movement::JumpCooldown;
using perlin::movement::RowedBoat;
using perlin::physics::java1122::BoatMedium;
using rig::Controls;
using rig::escape189;
using rig::move189;
using rig::row1201;
using rig::sense189;
using rig::sprint1201;
using rig::sprint189;
using rig::tick1201;
using rig::tick189;
using rig::Walker;

namespace {
    struct Terrain : World {
        std::map<std::array<int, 3>, uint16_t> blocks;
        bool ground = true, walls = false, limited = false;
        std::vector<Box> entities;
        bool CollisionChunkReady(int x, int) const override {
            return !limited || x < 1;
        }
        const std::vector<Box>* CollisionEntityBoxes() const override {
            return &entities;
        }
        uint16_t Raw(int x, int y, int z) const {
            if (auto i = blocks.find({x, y, z}); i != blocks.end())
                return i->second;
            if (ground && y == 0)
                return 16;
            if (walls && y > 0 && y < 20 && (x == 2 || z == 5))
                return 16;
            return 0;
        }
        std::map<std::array<int, 3>, uint16_t> modernStates;
        BlockShape Query(int x, int y, int z) const override;
    };
}

BlockShape Terrain::Query(int x, int y, int z) const {
    if (const auto it = modernStates.find({x, y, z}); it != modernStates.end())
        return java1201::Collision(it->second, x, z);

    return LegacyCollision(Raw(x, y, z), x, y, z, [&](int a, int b, int c) {
        return Raw(a, b, c);
    });
}

namespace {
    Walker Player(double x = .5, double y = 1, double z = .5) {
        Walker s;
        s.x = x;
        s.y = y;
        s.z = z;
        s.onGround = true;
        s.vy = -.0784000015258789;
        return s;
    }
    struct BoatTerrain : World {
        BoatMedium medium = BoatMedium::Air;

        BlockShape Query(int x, int y, int z) const override;
    };
}

BlockShape BoatTerrain::Query(int, int y, int) const {
    BlockShape block;
    if (medium == BoatMedium::Land && y == -1) {
        block.boxes.push_back({0, 0, 0, 1, 1, 1});
    } else if (y == 0 && medium != BoatMedium::Land && medium != BoatMedium::Air) {
        block.fluid = 1;
        block.fluidLevel = medium == BoatMedium::Water ? 0.375f : 8.f / 9.f;
        block.fluidDepth = medium == BoatMedium::FlowingWater ? 1 : 0;
    }

    return block;
}

TEST(JavaPhysics, BoatsMoveLikeTheClient) {
    struct Example {
        BoatMedium medium;
        double vx, vy, vz;
        float yaw, turn;
    };

    // The JAR returns these velocities before movement clips them against the floor.
    const Example examples[] = {
        {BoatMedium::Air, 0x1.b877fcap-3, -0x1.47ae13851eb85p-6, -0x1.2e160ap-4, 14.375f, 2.125f},
        {BoatMedium::Submerged, 0x1.a5b1008p-4, -0x1.dc65730675860p-7, -0x1.1d2f28p-6, 13.8125f, 1.5625f},
        {BoatMedium::FlowingWater, 0x1.b877fcap-3, 0x1.3c36113404ea5p-6, -0x1.2e160ap-4, 14.375f, 2.125f},
        {BoatMedium::Water, 0x1.b877fcap-3, 0x1.025cf2973ca6ep-6, -0x1.2e160ap-4, 14.375f, 2.125f},
        {BoatMedium::Land, 0x1.1f62f28p-3, -0x1.47ae13851eb85p-6, -0x1.2872e4p-5, 14.f, 1.75f},
    };

    BoatTerrain world;
    for (const auto& expected : examples) {
        world.medium = expected.medium;
        RowedBoat boat;
        boat.velocity = {0.25, 0.02, -0.125};
        boat.yaw = 12.25f;
        boat.turn = 1.25f;
        row1201(boat, world, {.right = true, .forward = true});

        EXPECT_EQ(boat.medium, expected.medium) << "boat contact classification";
        EXPECT_EQ(boat.velocity.x, expected.vx) << "drag and forward thrust";
        EXPECT_EQ(boat.velocity.z, expected.vz);
        EXPECT_EQ(boat.fallSpeed, expected.vy) << "boat gravity and buoyancy";
        EXPECT_EQ(boat.yaw, expected.yaw) << "boat rotational inertia";
        EXPECT_EQ(boat.turn, expected.turn);
    }

    struct Command {
        JavaVehicle::Steering controls;
        double vx, vz;
        float yaw;
        std::array<bool, 2> paddles;
    };

    const Command commands[] = {
        {{.left = true}, 0x1.6dea04p-14, 0x1.47a12cp-8, -1, {false, true}},
        {{.right = true}, -0x1.6dea04p-14, 0x1.47a14ep-8, 1, {true, false}},
        {{.left = true, .right = true}, 0, 0, 0, {false, false}},
        {{.forward = true, .back = true}, 0, 0x1.1eb852p-5, 0, {true, true}},
        {{.back = true}, 0, -0x1.47ae14p-8, 0, {false, false}},
    };

    world.medium = BoatMedium::Air;
    for (const auto& command : commands) {
        RowedBoat boat;
        boat.position = {.5, 1, .5};
        row1201(boat, world, command.controls, true);
        EXPECT_EQ(boat.velocity.x, command.vx) << "independent rowing keys with gravity disabled";
        EXPECT_EQ(boat.velocity.y, 0);
        EXPECT_EQ(boat.velocity.z, command.vz);
        EXPECT_EQ(boat.yaw, command.yaw);
        EXPECT_EQ(command.controls.paddles(), command.paddles) << "paddles follow rowing keys";
    }

    RowedBoat boat;
    boat.position.y = 0.2;
    boat.velocity = {0.25, -0.16, 0};
    row1201(boat, world);
    world.medium = BoatMedium::Water;
    const auto horizontal = boat.velocity.x;
    row1201(boat, world);
    EXPECT_EQ(boat.position.y, double(0.375f - 0.5625f) + 0.101)
        << "air to water transition preserves horizontal motion and stops falling";
    EXPECT_EQ(boat.velocity.y, 0);
    EXPECT_EQ(boat.velocity.x, horizontal);
}

TEST(JavaPhysics, BoatSeatsPaddlesAndHull) {
    EXPECT_EQ(java1201::BoatRiderYaw(120, 0), 105) << "passenger positive rotation limit";
    EXPECT_EQ(java1201::BoatRiderYaw(-120, 0), -105) << "passenger negative rotation limit";
    EXPECT_EQ(java1201::BoatRiderYaw(350, 10), 350) << "passenger view across a full turn";
    EXPECT_EQ(java1201::BoatRiderYaw(180, 0), 255) << "passenger view at half turn";

    const auto cow = java1201::PassengerFor("minecraft:cow", false, false);
    const auto animal = java1201::BoatSeat(0, false, false, true, false, cow);
    EXPECT_EQ(animal[1], double(0.04f)) << "animal in the second seat";
    EXPECT_EQ(animal[2], double(-0.6f + 0.2f));
    const auto shulker = java1201::PassengerFor("minecraft:shulker", false, false);
    EXPECT_EQ(java1201::BoatSeat(0, false, true, false, true, shulker)[1], 0.1875) << "shulker raft offset";
    EXPECT_EQ(java1201::PassengerFor("minecraft:skeleton", false, false).offset, -0.6)
        << "mob riding offsets";
    EXPECT_EQ(java1201::PassengerFor("minecraft:zombie", true, false).offset, 0);
    EXPECT_EQ(java1201::PassengerFor("minecraft:piglin", true, false).offset, -0.05);

    struct PaddleSample {
        int tick;
        float pitch;
        float left;
        float right;
    };

    constexpr PaddleSample samples[] = {
        {0, -0x1.4f1a6cp-1f, 0x1.525e22p-1f, 0x1.3d882ep+1f},
        {1, -0x1.765416p-1f, 0x1.217a06p-1f, 0x1.49c134p+1f},
        {2, -0x1.becea8p-1f, 0x1.414164p-2f, 0x1.69f78ap+1f},
        {7, -0x1.becea8p-1f, -0x1.920e74p-1f, 0x1.f6a354p+1f},
    };
    for (const auto& sample : samples) {
        const float phase = sample.tick * 0.3926991f;
        const auto left = java1201::PaddleAngles(phase, 0.5f, false);
        const auto right = java1201::PaddleAngles(phase, 0.5f, true);
        EXPECT_EQ(left[0], sample.pitch) << "left paddle model angles";
        EXPECT_EQ(left[1], sample.left);
        EXPECT_EQ(right[0], sample.pitch) << "right paddle model angles";
        EXPECT_EQ(right[1], sample.right);
    }

    const auto solo = java1201::BoatSeat(0, false, false, false, true);
    EXPECT_EQ(solo[0], 0) << "solo boat seat";
    EXPECT_EQ(solo[1], double(-0.45f));
    EXPECT_EQ(solo[2], 0);
    const auto front = java1201::BoatSeat(0, false, false, true, true);
    const auto rear = java1201::BoatSeat(0, false, false, true, false);
    EXPECT_EQ(front[2], double(0.2f)) << "two boat seats";
    EXPECT_EQ(rear[2], double(-0.6f));
    const auto raft = java1201::BoatSeat(90, true, true, false, true);
    EXPECT_EQ(raft[0], double(-0.15f)) << "rotated chest raft seat";
    EXPECT_EQ(raft[1], double(-0.1f));

    Terrain world;
    RowedBoat boat;
    boat.position = {0.5, 1, 0.5};
    boat.velocity.y = -.0784000015258789;

    row1201(boat, world, {.forward = true});
    EXPECT_TRUE(boat.onGround) << "boat hull rests on floor";
    EXPECT_EQ(boat.position.y, 1);
    EXPECT_GT(boat.velocity.z, 0) << "boat forward thrust";
    EXPECT_EQ(boat.velocity.x, 0);

    row1201(boat, world, {.left = true});
    EXPECT_EQ(boat.yaw, -1) << "boat left paddle turn";
    EXPECT_GT(boat.velocity.x, 0);

    world.ground = false;
    world.blocks[{0, 0, 0}] = 9 << 4;
    boat = {};
    boat.position = {0.5, 0.1, 0.5};
    row1201(boat, world);
    EXPECT_FALSE(boat.onGround) << "submerged hull receives buoyancy";
    EXPECT_GT(boat.velocity.y, -0.04);

    world.blocks.clear();
    world.blocks[{0, 1, 2}] = 16;
    boat.position = {0.5, 1, 1.3};
    boat.velocity = {0, -.0784000015258789, 0};
    boat.yaw = 0;
    row1201(boat, world, {.forward = true});
    EXPECT_EQ(boat.position.z, 2 - 1.375 / 2) << "boat hull stops at wall without stepping";
    EXPECT_EQ(boat.velocity.z, 0);
}

TEST(JavaPhysics, ModernInputTurnsWithTheYaw) {
    // Exact double components from the 1.20.1 client, before the final drag.
    struct Example {
        float forward;
        float right;
        float yaw;
        float speed;
        double x;
        double z;
    };

    constexpr Example examples[] = {
        {1, 0, 0, 0.1f, 0, 0x1.916873978d500p-4},
        {1, 1, 39, 0.1f, -0x1.975a687dac78cp-4, 0x1.56bf80bfcdcd4p-7},
        {1, 1, -127, 0.02f, 0x1.447cfba6075e6p-6, 0x1.6cfe87cd3adc4p-9},
        {0.0002f, 0, 0, 0.1f, 0, 0},
        {0.0004f, 0, 0, 0.1f, 0, 0x1.48d55b85688a0p-15},
        {1, -1, 33, 0.13f, 0x1.baedb07e286acp-6, 0x1.046b662b99294p-3},
    };

    Terrain world;
    for (const auto& example : examples) {
        auto state = Player();
        state.yaw = example.yaw;

        Controls controls;
        controls.speed = example.speed;
        controls.forward = example.forward;
        controls.strafe = example.right;
        tick1201(state, controls, {}, world);

        constexpr float drag = 0.6f * 0.91f;
        EXPECT_EQ(state.vx, example.x * drag) << "modern input X component after friction";
        EXPECT_EQ(state.vz, example.z * drag) << "modern input Z component after friction";

        const bool moved = example.x * example.x + example.z * example.z > 1e-7;
        EXPECT_EQ(state.x, 0.5 + (moved ? example.x : 0)) << "modern horizontal X displacement";
        EXPECT_EQ(state.z, 0.5 + (moved ? example.z : 0)) << "modern horizontal Z displacement";
    }
}

TEST(JavaPhysics, ModernSweepsStopAtFaces) {
    Terrain world;
    world.ground = false;
    world.entities.push_back({1, 1, 1, 2, 3, 2});

    // Raw displacements from the 1.20.1 client before its minimum movement check.
    constexpr double radius = 0.6f / 2.0;
    constexpr double correction = 0x1.ad7f29c000000p-25;
    constexpr double samples[][4] = {
        {0.0, 0.4, 0, 0},
        {5e-8, 0.4, -correction, correction},
        {2e-7, 0x1.9999980000000p-3, 0.4, -0.4},
    };

    for (const auto& [overlap, grazing, positive, negative] : samples) {
        const double left = 1 - radius + overlap;
        const double right = 2 + radius - overlap;
        const auto parallel = Body(Player(0.5, 1, left));
        const auto fromLeft = Body(Player(left, 1, 1.5));
        const auto fromRight = Body(Player(right, 1, 1.5));
        EXPECT_EQ(java1201::Sweep(world, parallel, 0.4, 0, 0).x, grazing) << "grazing a voxel face";
        EXPECT_EQ(java1201::Sweep(world, fromLeft, 0.4, 0, 0).x, positive) << "positive voxel sweep";
        EXPECT_EQ(java1201::Sweep(world, fromRight, -0.4, 0, 0).x, negative) << "negative voxel sweep";
    }

    world.entities.clear();
    world.modernStates[{1, 1, 0}] = 2029;
    const auto body = Body(Player(0.4, 1, 0.5));
    const auto clipped = java1201::Sweep(world, body, 0.1, 0, 0);
    EXPECT_EQ(clipped.box.x1, 0.75) << "east piston rod reaches outside its owning cell";

    world.modernStates.clear();
    const auto distant = Body(Player(16777216.5, 1, 0.5));
    world.entities.push_back({16777217, 1, 0, 16777218, 2, 1});
    EXPECT_EQ(java1201::Sweep(world, distant, 0.5, 0, 0).box.x1, 16777217)
        << "double precision entity contact";
}

TEST(JavaPhysics, ModernCornersAndSteps) {
    Terrain world;
    world.blocks[{1, 1, 1}] = 16;
    world.blocks[{1, 2, 1}] = 16;

    // Sweeps of a 0.6f-wide player against the same two-block corner in the client JAR.
    constexpr double clipped = 0x1.9999980000000p-3;
    constexpr double sweeps[][4] = {
        {0.3, 0.4, clipped, 0.4},
        {0.4, 0.3, 0.4, clipped},
        {0.4, 0.4, 0.4, clipped},
    };

    for (const auto& [x, z, expectedX, expectedZ] : sweeps) {
        auto state = Player();
        state.vx = x;
        state.vz = z;
        tick1201(state, {}, {}, world);

        EXPECT_EQ(state.x, 0.5 + expectedX) << "modern collision axis order";
        EXPECT_EQ(state.z, 0.5 + expectedZ);
        EXPECT_EQ(state.horizontalCollisionX, (x != expectedX)) << "modern corner X contact";
        EXPECT_EQ(state.horizontalCollisionZ, (z != expectedZ)) << "modern corner Z contact";
        EXPECT_TRUE(state.onGround) << "modern corner ground contact";
        EXPECT_EQ(state.y, 1);
    }

    world.blocks.clear();
    world.blocks[{1, 1, 0}] = 44 << 4;
    auto state = Player();
    state.vx = 0.4;
    tick1201(state, {}, {}, world);
    EXPECT_EQ(state.y, 1.5) << "modern step onto a lower slab";
    EXPECT_EQ(state.x, 0.9);
    EXPECT_TRUE(state.onGround);

    world.blocks[{0, 3, 0}] = 16;
    state = Player();
    state.vx = 0.4;
    tick1201(state, {}, {}, world);
    EXPECT_EQ(state.x, 0.5 + clipped) << "modern step blocked by low ceiling";
    EXPECT_EQ(state.y, 1);
}

TEST(JavaPhysics, ModernSprint) {
    auto state = Player();
    bool sprinting = false;
    int tapTicks = 0;
    rig::Sprint input;
    input.forward = 1;

    sprint1201(state, input, sprinting, tapTicks);
    EXPECT_FALSE(sprinting) << "modern sprint first tap";
    EXPECT_EQ(tapTicks, 7);
    input.forward = 0;
    sprint1201(state, input, sprinting, tapTicks);
    input.forward = 1;
    sprint1201(state, input, sprinting, tapTicks);
    EXPECT_TRUE(sprinting) << "modern sprint second tap";

    input.previousForward = true;
    for (int tick = 0; tick < 650; ++tick)
        sprint1201(state, input, sprinting, tapTicks);

    EXPECT_TRUE(sprinting) << "modern sprint continues while moving";
    input.forward = 0.3f;
    sprint1201(state, input, sprinting, tapTicks);
    EXPECT_TRUE(sprinting) << "reduced forward impulse while already sprinting";
    state.horizontalCollision = true;
    sprint1201(state, input, sprinting, tapTicks);
    EXPECT_FALSE(sprinting) << "blocking wall ends sprint";

    state.horizontalCollision = false;
    input.forward = 1;
    input.key = true;
    input.enoughFood = false;
    sprint1201(state, input, sprinting, tapTicks);
    EXPECT_FALSE(sprinting) << "hunger blocks sprint";
}

TEST(JavaPhysics, ModernBlockShapes) {
    const auto slab = java1201::Collision(11021, 0, 0);
    EXPECT_EQ(slab.fluid, 1) << "waterlogged slab keeps liquid and collision";
    EXPECT_EQ(slab.fluidLevel, 8.f / 9.f);
    ASSERT_EQ(slab.boxes.size(), 1);
    EXPECT_EQ(slab.boxes.front().y0, 0.5) << "dry slab variant";
    EXPECT_FALSE(java1201::Collision(11022, 0, 0).fluid);
    EXPECT_TRUE(java1201::Collision(5772, 0, 0).Empty()) << "thin snow has no collision";
    EXPECT_EQ(java1201::Selection(5772, 0, 0).front().y1, 0.125) << "thin snow has an outline";
    EXPECT_EQ(java1201::Collision(5817, 0, 0).boxes.front().y1, 1.5) << "fence collision";
    EXPECT_EQ(java1201::Collision(12800, 0, 0).friction, 0.989f) << "blue ice friction";
    EXPECT_EQ(java1201::Collision(19304, 0, 0).speedFactor, 0.4f) << "honey slowdown";
    EXPECT_EQ(java1201::Collision(12804, 0, 0).boxes.front().x0, 0.15625) << "bamboo origin offset";
    EXPECT_NE(java1201::Collision(12804, 17, -2).boxes.front().x0, 0.15625) << "bamboo position offset";
}

TEST(JavaPhysics, RestoredBlocks) {
    // Measured with the 1.20.1 voxel intersection used after prediction acknowledgement.
    const std::array<std::pair<double, bool>, 5> examples{{
        {-2e-7, false},
        {0.0, false},
        {5e-8, false},
        {2e-7, true},
        {0.25, true},
    }};

    for (const auto& [overlap, expected] : examples) {
        const auto player = Player(1 - kHalfWidth + overlap, 0, 0.5);
        EXPECT_EQ(java1201::OverlapsBlock(player, 1, 1, 0, 0, false, false), expected)
            << "restored block intersection threshold";
    }

    auto player = Player(0.5, 0, 0.5);
    EXPECT_FALSE(java1201::OverlapsBlock(player, 5772, 0, 0, 0, false, false))
        << "a restored outline without collision cannot move the player";
    EXPECT_TRUE(java1201::OverlapsBlock(player, 11021, 0, 1, 0, false, false))
        << "standing player overlaps the upper slab";
    player.collisionHeight = 1.5f;
    EXPECT_FALSE(java1201::OverlapsBlock(player, 11021, 0, 1, 0, false, false))
        << "crouched player just fits under the upper slab";
    EXPECT_FALSE(java1201::OverlapsBlock(player, 20943, 0, 0, 0, false, false))
        << "powder snow accepts an ordinary player";
    player.fallDistance = 3;
    EXPECT_TRUE(java1201::OverlapsBlock(player, 20943, 0, 0, 0, false, false))
        << "powder snow can stop a falling player";

    player.vx = 0.125;
    player.vz = -0.5;
    ApplyPositionCorrection(player, 10, 65, 12, 7);
    EXPECT_EQ(player.vx, 0.125) << "restoring a predicted block preserves velocity";
    EXPECT_EQ(player.vy, -0.0784000015258789);
    EXPECT_EQ(player.vz, -0.5);
}

TEST(JavaPhysics, ModernContacts) {
    Terrain world;
    world.ground = false;
    auto& block = world.modernStates[{0, 0, 0}];
    block = 20943;
    rig::Travel travel;
    auto state = Player();
    tick1201(state, {}, travel, world);
    EXPECT_LT(state.y, 1) << "powder snow without boots";
    ASSERT_TRUE(state.stuck);
    EXPECT_EQ(state.stuck->vertical, 1.5f);

    travel.leatherBoots = true;
    state = Player();
    tick1201(state, {}, travel, world);
    EXPECT_EQ(state.y, 1) << "leather boots support player on powder snow";
    EXPECT_TRUE(state.onGround);

    Controls sneak;
    sneak.sneak = true;
    tick1201(state, sneak, travel, world);
    EXPECT_LT(state.y, 1) << "sneak to enter powder snow";
    EXPECT_FALSE(state.onGround);

    state = Player();
    state.fallDistance = 3;
    state.onGround = false;
    state.vy = -0.5;
    tick1201(state, {}, {}, world);
    EXPECT_EQ(state.y, double(0.9f)) << "powder snow cushions a long fall";
    EXPECT_TRUE(state.onGround);

    block = 18232;
    state = Player();
    tick1201(state, {}, {}, world);
    EXPECT_EQ(state.y, 1) << "scaffolding supports player from above";
    EXPECT_TRUE(state.onGround);
    tick1201(state, sneak, {}, world);
    EXPECT_LT(state.y, 1) << "descend through scaffolding";
    EXPECT_FALSE(state.onGround);
    const double inside = state.y;
    tick1201(state, sneak, {}, world);
    EXPECT_LT(state.y, inside) << "sneak on scaffolding differs from ladder";

    block = 19304;
    state = Player(1.25, 0.8, 0.5);
    state.onGround = false;
    state.vy = -0.25;
    state.vz = 0.1;
    tick1201(state, {}, {}, world);
    EXPECT_EQ(state.fallDistance, 0) << "honey side slide";
    EXPECT_EQ(state.vy, (-0.05 - 0.08) * 0.98f);
    EXPECT_EQ(state.vz, (0.1 * 0.2) * 0.91f) << "honey horizontal slide";

    for (const auto& [id, factor] : std::array{std::pair{18434, 0.8f}, std::pair{2004, 0.25f}}) {
        block = id;
        state = Player(0.5, 0.5, 0.5);
        state.onGround = false;
        tick1201(state, {}, {}, world);
        state.vx = 0.1;
        tick1201(state, {}, {}, world);
        EXPECT_EQ(state.x, 0.5 + 0.1 * factor) << "delayed bush or web slowdown";
        EXPECT_EQ(state.vx, 0);
    }
}

TEST(JavaPhysics, ReplaysAModernTrajectory) {
    struct Frame {
        double x, y, z;
        double vx, vy, vz;
        bool grounded;
    };
    static constexpr Frame frames[] = {
#include "../1.20.1/java1201_trajectory.inc"
    };
    static_assert(std::size(frames) == 32);

    Terrain world;
    world.entities.push_back({-5, 1, 4, 5, 4, 5});
    auto state = Player();

    for (size_t tick = 0; tick < std::size(frames); ++tick) {
        Controls input;
        input.sprint = tick >= 4 && tick < 14;
        input.speed = input.sprint ? 0.13f : 0.1f;
        input.jump = tick == 6;
        input.forward = tick < 20 ? 1 : 0;
        input.strafe = tick >= 12 && tick < 22 ? 1 : 0;
        tick1201(state, input, {}, world);

        const auto& expected = frames[tick];
        SCOPED_TRACE(testing::Message() << "tick " << tick);
        EXPECT_EQ(state.x, expected.x);
        EXPECT_EQ(state.y, expected.y);
        EXPECT_EQ(state.z, expected.z);
        EXPECT_EQ(state.vx, expected.vx);
        EXPECT_EQ(state.vy, expected.vy);
        EXPECT_EQ(state.vz, expected.vz);
        EXPECT_EQ(state.onGround, expected.grounded) << "movement trace ground contact";
    }
}

TEST(JavaPhysics, ModernEscape) {
    Terrain world;
    world.modernStates[{0, 1, 0}] = 1;
    auto state = Player(0.05, 1, 0.5);
    tick1201(state, {}, {}, world);
    EXPECT_EQ(state.x, -0.05) << "escape stone toward west by exactly 0.1";
    EXPECT_EQ(state.z, 0.5);

    world.modernStates[{0, 1, 0}] = 519;
    state = Player(0.05, 1, 0.5);
    tick1201(state, {}, {}, world);
    EXPECT_EQ(state.x, 0.05) << "glass has full collision without suffocation";
    EXPECT_EQ(state.z, 0.5);

    world.modernStates[{0, 1, 0}] = 5851;
    state = Player(0.05, 1.875, 0.5);
    tick1201(state, {}, {}, world);
    EXPECT_EQ(state.x, 0.05) << "soul sand surface allows contact";
    EXPECT_EQ(state.z, 0.5);

    state = Player(0.05, 1.85, 0.5);
    tick1201(state, {}, {}, world);
    EXPECT_EQ(state.x, -0.05) << "soul sand beneath its surface pushes the player out";
    EXPECT_EQ(state.z, 0.5);
}

TEST(JavaPhysics, ModernPoseTransitions) {
    Terrain world;
    world.entities.push_back({1, 2.5, 0, 2, 3, 1});
    auto state = Player();
    state.collisionHeight = 1.5f;
    state.vx = 0.4;
    tick1201(state, {}, {}, world);
    EXPECT_EQ(state.x, 0.9) << "release sneak while entering low gap";
    EXPECT_EQ(state.collisionHeight, 1.5f);

    state = Player();
    state.vx = 0.4;
    Controls sneak;
    sneak.sneak = true;
    tick1201(state, sneak, {}, world);
    EXPECT_EQ(state.x, 1 - kHalfWidth) << "crouch after first sweep";
    EXPECT_EQ(state.collisionHeight, 1.5f);

    world.entities.clear();
    world.modernStates[{0, 2, 0}] = 1;
    world.modernStates[{1, 2, 0}] = 11022;
    state = Player();
    state.collisionHeight = 0.6f;
    state.swims = true;
    tick1201(state, {}, {}, world);
    EXPECT_FALSE(state.swims) << "leave water in tunnel";
    EXPECT_TRUE(state.crawls);
    EXPECT_EQ(state.collisionHeight, 0.6f);
    state.vx = 1;
    tick1201(state, {}, {}, world);
    EXPECT_FALSE(state.crawls) << "expand to crouch under upper slab";
    EXPECT_EQ(state.collisionHeight, 1.5f);
    state.vx = 1;
    tick1201(state, {}, {}, world);
    EXPECT_EQ(state.collisionHeight, 1.8f) << "stand on leaving the slab";

    world = Terrain{};
    for (const double overlap : {5e-8, 2e-7}) {
        world.entities = {{0, 1.0 + double(1.8f) - overlap, 0, 1, 4, 1}};
        state = Player();
        state.collisionHeight = 1.5f;
        tick1201(state, {}, {}, world);
        EXPECT_EQ(state.collisionHeight, (overlap < 1e-7 ? 1.8f : 1.5f)) << "pose clearance at entity face";
    }

    world.entities = {{0, 1.5, 0, 1, 3, 1}};
    state = Player();
    state.collisionHeight = 1.5f;
    tick1201(state, {}, {}, world);
    EXPECT_EQ(state.collisionHeight, 1.5f) << "preserve pose when all candidates intersect";

    world.entities.clear();
    world.blocks[{0, 2, 0}] = 9 << 4;
    state = Player();
    Controls sprint;
    sprint.sprint = true;
    tick1201(state, sprint, {}, world);
    EXPECT_TRUE(state.inWater) << "water at eyes alone cannot start swimming";
    EXPECT_FALSE(state.swims);

    world.blocks[{0, 1, 0}] = 9 << 4;
    tick1201(state, sprint, {}, world);
    EXPECT_TRUE(state.swims) << "swim with feet and eyes underwater";
    EXPECT_EQ(state.collisionHeight, 0.6f);
    world.blocks[{0, 2, 0}] = 16;
    tick1201(state, {}, {}, world);
    EXPECT_FALSE(state.swims) << "retain low eye height underwater after sprint ends";
    EXPECT_TRUE(state.crawls);
    EXPECT_TRUE(java1201::Underwater(state, world));
}

TEST(JavaPhysics, ModernEnchantedTravel) {
    Terrain world;
    auto normal = Player();
    auto enchanted = normal;
    Controls controls;
    controls.sneak = true;
    controls.forward = 1;
    rig::Travel travel;
    travel.swiftSneak = 3;
    tick1201(normal, controls, {}, world);
    tick1201(enchanted, controls, travel, world);
    EXPECT_GT(enchanted.z, normal.z) << "swift sneak increases crouched movement";

    world.modernStates[{0, 0, 0}] = 5851;
    normal = Player(0.5, 0.875, 0.5);
    normal.vz = 0.1;
    enchanted = normal;
    travel.soulSpeed = true;
    tick1201(normal, {}, {}, world);
    tick1201(enchanted, {}, travel, world);
    EXPECT_GT(enchanted.vz, normal.vz) << "soul speed bypasses soul sand drag";
    EXPECT_GT(normal.vz, 0);
}

TEST(JavaPhysics, ModernFlightAndLava) {
    Terrain world;
    world.ground = false;
    auto state = Player(0.5, 3, 0.5);
    state.onGround = false;
    state.vy = 0;

    Controls controls;
    controls.jump = true;
    controls.forward = 1;
    controls.flying = true;
    controls.sprint = true;
    tick1201(state, controls, {}, world);
    EXPECT_EQ(state.y, 3 + double(3.f * controls.flySpeed)) << "flight ascent";
    EXPECT_EQ(state.vy, double(3.f * controls.flySpeed) * 0.6) << "flight vertical drag";
    EXPECT_EQ(state.z, 0.5 + double(0.98f) * double(0.1f)) << "sprint flight speed";

    world.blocks[{0, 3, 1}] = 16;
    controls.noClip = true;
    state.vz = 1;
    tick1201(state, controls, {}, world);
    EXPECT_GT(state.z, 1) << "spectator passes through wall";
    EXPECT_FALSE(state.collision);

    world.blocks.clear();
    world.blocks[{0, 3, 0}] = 11 << 4;
    state = Player(0.5, 3, 0.5);
    state.vy = 0;
    state.onGround = false;
    tick1201(state, {}, {}, world);
    EXPECT_TRUE(state.inLava) << "deep lava gravity";
    EXPECT_EQ(state.vy, -0.02);
    state.y = 3.75;
    state.hasBox = false;
    state.vy = 0;
    tick1201(state, {}, {}, world);
    EXPECT_TRUE(state.inLava) << "shallow lava gravity";
    EXPECT_EQ(state.vy, -0.025);
}

TEST(JavaPhysics, ModernKnockbackVectors) {
    using namespace java1201;
    struct Example {
        bool ground;
        double resistance;
        double strength;
        double x;
        double z;
        Velocity expected;
    };

    constexpr Example cases[] = {
        {true, 0, 0.5, 0, -1, {0.0625, 0.375, 0.3125}},
        {false, 0, 1, 1, 0, {-0.9375, -0.25, -0.1875}},
        {true, 0.25, 0.5, 0, -1, {0.0625, 0.25, 0.1875}},
        {true, 1, 0.5, 1, 0, {0.125, -0.25, -0.375}},
        {true, 0.5, 0.4f, 1, 0, {-0x1.19999ap-3, 0x1.333334p-4, -0.1875}},
        {true, 0.125, 1.5, 0.5, -0.75, {-0x1.54c22f24ea145p-1, 0.4, 0x1.cf2346b75f1e8p-1}},
    };
    constexpr Velocity initial{0.125, -0.25, -0.375};
    for (const auto& test : cases) {
        const auto motion =
            LivingKnockback(initial, test.ground, test.resistance, test.strength, test.x, test.z);
        EXPECT_EQ(motion, test.expected) << "client knockback vector";
    }

    EXPECT_EQ(ObjectKnockback(initial, 2, 0), (Velocity{0.125, -0.15, 0.625})) << "object push is additive";
}

TEST(JavaPhysics, ModernAttacks) {
    using namespace java1201;
    auto state = Player();
    AttackInput input;
    input.charged = true;
    input.speed = 0.1f;
    input.sword = true;
    input.knockback = 2;
    auto hit = PredictAttack(state, input, "minecraft:player");
    EXPECT_TRUE(hit.accepted) << "stationary sword sweep";
    EXPECT_TRUE(hit.sweep);
    EXPECT_FALSE(hit.critical);
    EXPECT_EQ(hit.knockback, 2);

    input.walked = input.speed;
    EXPECT_FALSE(PredictAttack(state, input, "minecraft:player").sweep)
        << "walk speed boundary excludes sweep";
    input.walked = 0;
    input.sprinting = true;
    for (const auto* type : {"player", "boat", "chest_boat", "end_crystal", "minecart", "chest_minecart",
                             "furnace_minecart", "command_block_minecart", "tnt_minecart", "hopper_minecart",
                             "spawner_minecart", "fireball", "shulker_bullet"}) {
        hit = PredictAttack(state, input, std::string("minecraft:") + type);
        EXPECT_TRUE(hit.accepted) << "charged sprint adds one knockback level";
        EXPECT_FALSE(hit.sweep);
        EXPECT_EQ(hit.knockback, 3);
    }

    for (const auto* type : {"zombie", "pig", "armor_stand", "item_frame", "painting", "item"}) {
        hit = PredictAttack(state, input, std::string("minecraft:") + type);
        EXPECT_FALSE(hit.accepted) << "no local impulse on rejected or consumed attack";
        EXPECT_FALSE(hit.knockback);
    }

    input.charged = false;
    hit = PredictAttack(state, input, "minecraft:player");
    EXPECT_EQ(hit.knockback, 2) << "weak hit retains enchanted knockback";
    EXPECT_FALSE(hit.sweep);
    EXPECT_FALSE(hit.critical);

    state.onGround = false;
    state.fallDistance = 1;
    input.charged = true;
    EXPECT_FALSE(PredictAttack(state, input, "minecraft:player").critical) << "sprint prevents critical";
    input.sprinting = false;
    EXPECT_TRUE(PredictAttack(state, input, "minecraft:player").critical) << "falling critical";
    EXPECT_FALSE(PredictAttack(state, input, "minecraft:boat").critical) << "critical requires living target";
    for (bool* condition : {&input.blind, &input.riding, &state.onClimbable, &state.inWater}) {
        *condition = true;
        EXPECT_FALSE(PredictAttack(state, input, "minecraft:player").critical) << "critical exclusion";
        *condition = false;
    }

    const Box primary{2, 1, 0, 3, 2, 1};
    EXPECT_TRUE(WithinSweep(state, primary, {3, 1, 0, 3.5, 2, 1})) << "nearby sweep victim";
    EXPECT_FALSE(WithinSweep(state, primary, {3.25, 1, 0, 3.75, 2, 1}))
        << "sweep radius strictly below three";
    EXPECT_FALSE(WithinSweep(state, primary, {2, 2.25, 0, 2.5, 3, 1})) << "vertical sweep limit";
}

TEST(JavaPhysics, ModernTravel) {
    EXPECT_EQ(java1201::AttackStrength(4, 4.0, 0.0f), 0.8f) << "attack indicator at tick start";
    EXPECT_EQ(java1201::AttackStrength(4, 4.0), 0.9f) << "sprint attack threshold";
    EXPECT_EQ(java1201::AttackStrength(5, 4.0), 1.0f) << "full attack strength";
    EXPECT_EQ(java1201::AttackStrength(5, 0.0), 0.0f) << "zero attack speed";

    Terrain world;
    world.ground = false;
    auto state = Player(0.5, 80, 0.5);
    state.onGround = false;
    state.vy = 0;

    Controls controls;
    rig::Travel travel;
    travel.glide = true;
    tick1201(state, controls, travel, world);

    EXPECT_TRUE(state.glides) << "gliding pose";
    EXPECT_EQ(state.collisionHeight, 0.6f);
    EXPECT_LT(std::abs(state.vy + 0.018 * double(0.98f)), 1e-10) << "level glide descent";
    EXPECT_NEAR(state.vz, 0.0018 * double(0.99f), 1e-10) << "glide lift into forward motion";

    travel.glide = false;
    travel.slowFalling = true;
    state.vy = 0;
    tick1201(state, controls, travel, world);
    EXPECT_FALSE(state.glides) << "slow falling";
    EXPECT_LT(std::abs(state.vy + 0.01 * double(0.98f)), 1e-10);

    travel.slowFalling = false;
    travel.levitation = 1;
    state.vy = 0;
    tick1201(state, controls, travel, world);
    EXPECT_NEAR(state.vy, 0.01 * double(0.98f), 1e-10);

    travel.levitation = 0;
    controls.sneak = true;
    tick1201(state, controls, travel, world);
    EXPECT_EQ(state.collisionHeight, 1.5f) << "modern crouch box";

    Terrain water;
    water.ground = false;
    water.blocks[{0, 3, 0}] = 9 << 4;
    water.blocks[{0, 4, 0}] = 9 << 4;
    state = Player(0.5, 3, 0.5);
    controls.sneak = false;
    controls.sprint = true;
    controls.forward = 1;
    tick1201(state, controls, travel, water);
    EXPECT_TRUE(state.swims) << "sprint swimming";
    EXPECT_GT(state.vz, 0);
    EXPECT_EQ(state.collisionHeight, 0.6f);

    state.y = 3.7;
    state.hasBox = false;
    state.vy = 0;
    tick1201(state, controls, travel, water);
    tick1201(state, controls, travel, water);
    EXPECT_TRUE(state.swims) << "short swimming box across two water blocks";
    EXPECT_TRUE(state.inWater);
}

namespace {
    double Volume(const Box& box) {
        return std::max(0.0, box.x1 - box.x0) * std::max(0.0, box.y1 - box.y0) *
               std::max(0.0, box.z1 - box.z0);
    }

    bool SameVolume(const std::vector<Box>& observed, const std::vector<Box>& expected) {
        // All coordinates here are exact binary fractions. Java can partition a single
        // solid differently depending on which direction its rod points.
        double difference = 0;
        for (const auto& a : observed) {
            difference += Volume(a);
            for (const auto& b : expected) {
                difference -= 2 * Volume({std::max(a.x0, b.x0), std::max(a.y0, b.y0), std::max(a.z0, b.z0),
                                          std::min(a.x1, b.x1), std::min(a.y1, b.y1), std::min(a.z1, b.z1)});
            }
        }

        for (const auto& b : expected)
            difference += Volume(b);

        return difference == 0;
    }
}

// The values of the next tests were read from the 1.8.9 client.
TEST(JavaPhysics, FencesWallsAndPanesJoinLikeTheClient) {
    const auto joined = [](int id) {
        std::vector<int> others;
        for (int other = 1; other < 256; ++other)
            if (Connects(id, other))
                others.push_back(other);
        return others;
    };
    for (const int id : {85, 139}) {
        const auto others = joined(id);
        for (const int other : {1, 52, 88, 107, 120, 165, 174})
            EXPECT_TRUE(std::ranges::contains(others, other)) << id << " joins " << other;
        for (const int other : {18, 20, 46, 86, 89, 91, 103, 138, 166, 169})
            EXPECT_FALSE(std::ranges::contains(others, other)) << id << " does not join " << other;
    }
    const auto pane = joined(101);
    for (const int other : {1, 18, 20, 46, 88, 89, 95, 102, 103, 161, 174})
        EXPECT_TRUE(std::ranges::contains(pane, other)) << "a pane joins " << other;
    for (const int other : {52, 85, 120, 138, 165, 166})
        EXPECT_FALSE(std::ranges::contains(pane, other)) << "a pane does not join " << other;

    const auto tntToTheWest = [](int x, int y, int z) -> uint16_t {
        return x == -1 && y == 0 && z == 0 ? 46 << 4 : 0;
    };
    EXPECT_EQ(LegacyCollision(85 << 4, 0, 0, 0, tntToTheWest).boxes.front().x0, .375);
    EXPECT_EQ(perlin::physics::java1122::Collision(85 << 4, 0, 0, 0, tntToTheWest).boxes.front().x0, 0)
        << "1.12.2 keeps its own rule";
}

TEST(JavaPhysics, PistonHeadShaftsAreNotCentered) {
    const auto air = [](int, int, int) -> uint16_t {
        return 0;
    };
    const Box shafts[] = {{.25, .375, .25, .75, .625, 1},
                          {.25, .375, 0, .75, .625, .75},
                          {.375, .25, .25, .625, .75, 1},
                          {0, .375, .25, .75, .625, .75}};
    for (int face = 2; face < 6; ++face) {
        const auto state = static_cast<uint16_t>(34 << 4 | face);
        const auto shape = LegacyCollision(state, 0, 0, 0, air);
        ASSERT_EQ(shape.boxes.size(), 2u);
        EXPECT_TRUE(SameVolume({shape.boxes[1]}, {shafts[face - 2]})) << "face " << face;
    }
}

TEST(JavaPhysics, AimsAtTheBoxesOfTheClient) {
    const auto aim = [](int id, int meta, std::map<std::array<int, 3>, uint16_t> nearby = {}) {
        return SelectionBoxes(static_cast<uint16_t>(id << 4 | meta), 0, 0, 0,
                              [&](int x, int y, int z) -> uint16_t {
                                  const auto found = nearby.find({x, y, z});
                                  return found == nearby.end() ? 0 : found->second;
                              });
    };
    struct Sample {
        const char* name;
        std::vector<Box> aimed;
        Box expected;
    };
    const uint16_t stone = 1 << 4;
    const Sample samples[] = {
        {"chest", aim(54, 2), {.0625, 0, .0625, .9375, .875, .9375}},
        {"double chest", aim(54, 2, {{{1, 0, 0}, 54 << 4}}), {.0625, 0, .0625, 1, .875, .9375}},
        {"farmland", aim(60, 0), {0, 0, 0, 1, .9375, 1}},
        {"open gate", aim(107, 4), {0, 0, .375, 1, 1, .625}},
        {"fence corner", aim(85, 0, {{{-1, 0, 0}, stone}, {{0, 0, 1}, stone}}), {0, 0, .375, .625, 1, 1}},
        {"straight wall",
         aim(139, 0, {{{-1, 0, 0}, stone}, {{1, 0, 0}, stone}}),
         {0, 0, .3125, 1, .8125, .6875}},
        {"pressed button", aim(77, 9), {0, .375, .3125, .0625, .625, .6875}},
        {"tall grass", aim(31, 1), {0.5f - 0.4f, 0, 0.5f - 0.4f, 0.5f + 0.4f, 0.8f, 0.5f + 0.4f}},
        {"rising rail", aim(66, 2), {0, 0, 0, 1, .625, 1}},
        {"cauldron", aim(118, 0), {0, 0, 0, 1, 1, 1}},
        {"wall skull", aim(144, 3), {.25, .25, 0, .75, .75, .5}},
    };
    for (const auto& sample : samples) {
        ASSERT_EQ(sample.aimed.size(), 1u) << sample.name;
        EXPECT_TRUE(SameVolume(sample.aimed, {sample.expected})) << sample.name;
    }
    for (const int id : {0, 9, 11, 36, 51})
        EXPECT_TRUE(aim(id, 0).empty()) << id << " cannot be aimed at";
}

TEST(JavaPhysics, PistonCollisionShapes) {
    struct Sample {
        uint8_t face;
        bool extending;
        bool source;
        uint16_t payload;
        uint8_t tick;
        std::vector<Box> boxes;
    };

    const Sample samples[] = {
#include "../1.20.1/java1201_pistons.inc"
    };

    for (const auto& sample : samples) {
        java1201::MovingBlock block{{0, 0, 0},        sample.payload, sample.face,
                                    sample.extending, sample.source,  sample.tick};
        const auto shape = java1201::PistonCollision(block);
        EXPECT_TRUE(SameVolume(shape.boxes, sample.boxes)) << "moving piston collision differs from 1.20.1";
    }
}

TEST(JavaPhysics, PistonActions) {
    using namespace java1201;

    std::map<PistonCell, uint16_t> cells;
    PistonWorld world{-64, 320, {}, [&](PistonCell cell) {
                          return cells[cell];
                      }};

    const PistonCell base{0, 1, 0};
    cells[base] = 2018;
    for (int i = 1; i <= 12; ++i)
        cells[{i, 1, 0}] = 1;

    const auto full = PlanPiston(world, base, false, 0, 5);
    ASSERT_EQ(full.size(), 14) << "twelve blocks and an extending head";
    EXPECT_TRUE(full.back().motion->source);
    EXPECT_EQ(full.front().position, (PistonCell{13, 1, 0})) << "last payload";
    EXPECT_EQ(full.front().motion->state, 1);
    cells[{13, 1, 0}] = 1;
    EXPECT_TRUE(PlanPiston(world, base, false, 0, 5).empty()) << "a thirteenth block blocks extension";

    cells = {{base, 2018}, {{1, 1, 0}, 10224}, {{1, 2, 0}, 1}, {{2, 2, 0}, 2354}};
    EXPECT_TRUE(PlanPiston(world, base, false, 0, 5).empty()) << "obsidian blocks a slime side branch";
    cells[{1, 2, 0}] = 19304;
    ASSERT_EQ(PlanPiston(world, base, false, 0, 5).size(), 3) << "slime does not pull honey";
    cells[{1, 2, 0}] = 1;
    cells[{2, 2, 0}] = 0;
    ASSERT_EQ(PlanPiston(world, base, false, 0, 5).size(), 5) << "slime pulls an adjacent block";
    cells = {{base, 2018}, {{1, 1, 0}, 2005}};
    EXPECT_FALSE(PlanPiston(world, base, false, 0, 5).front().motion) << "extension destroys grass";
    cells = {{base, 1993}, {{1, 1, 0}, 2030}, {{2, 1, 0}, 1}};
    const auto retract = PlanPiston(world, base, true, 1, 5);
    ASSERT_EQ(retract.size(), 3) << "sticky piston retracts with a payload";
    EXPECT_EQ(retract[1].position, (PistonCell{1, 1, 0}));
    EXPECT_EQ(retract[1].motion->state, 1);
    EXPECT_EQ(retract[2].motion->state, 1999);
    EXPECT_EQ(PlanPiston(world, base, true, 2, 5).size(), 2) << "short pulse releases the payload";
    EXPECT_TRUE(PlanPiston(world, base, false, 1, 5).empty()) << "stale action on wrong piston type";
    world.motion = [](PistonCell position) {
        return MovingBlock{position, 1, 5, true, false, 1};
    };
    cells[{2, 1, 0}] = 2065;
    const auto release = PlanPiston(world, base, true, 1, 5);
    EXPECT_EQ(release.front().position, (PistonCell{2, 1, 0}))
        << "a rapid reversal finishes the moving payload in place";
    EXPECT_EQ(release.front().wire, 1);
    EXPECT_FALSE(release.front().motion);

    cells = {{base, 2018}, {{1, 1, 0}, 1}};
    world.border = {-5, -5, 2, 5, true};
    EXPECT_TRUE(PlanPiston(world, base, false, 0, 5).empty()) << "a piston cannot push through the border";
    cells = {{{0, 319, 0}, 2021}};
    EXPECT_TRUE(PlanPiston(world, {0, 319, 0}, false, 0, 1).empty()) << "build height limits extension";
}

TEST(JavaPhysics, PistonsPushThePlayer) {
    Terrain world;
    auto player = Player(1 + kHalfWidth);
    std::array<java1201::MovingBlock, 1> blocks{{{{1, 1, 0}, 2029, 5, true, true}}};
    java1201::PushPlayer(player, world, blocks);
    EXPECT_LT(std::abs(player.x - kHalfWidth - 1.51), 1e-12) << "first half step separates the player";
    blocks[0].tick = 1;
    java1201::PushPlayer(player, world, blocks);
    EXPECT_LT(std::abs(player.x - kHalfWidth - 2.01), 1e-12) << "second half step preserves clearance";

    player = Player(1 + kHalfWidth);
    blocks[0] = {{1, 1, 0}, 10224, 5, true, false};
    world.walls = true;
    java1201::PushPlayer(player, world, blocks);
    EXPECT_EQ(player.vx, 1) << "slime velocity and wall clipping";
    EXPECT_EQ(Body(player).x1, 2);

    player = Player(0.5, 1.9375);
    blocks[0].state = 19304;
    java1201::PushPlayer(player, world, blocks);
    EXPECT_EQ(player.x, 1) << "honey carries a grounded player";
    player = Player(0.5, 1.9375);
    player.onGround = false;
    java1201::PushPlayer(player, world, blocks);
    EXPECT_EQ(player.x, 0.5) << "honey does not carry an airborne player";
}

// Reference generated with the 1.8.9 JAR (3870888a). See docs/java189-movement-parity.md.
TEST(JavaPhysics, ReplaysJava189Traces) {
    struct Course : World {
        int floorId = 1, obstacle = 0;
        uint16_t Raw(int x, int y, int z) const {
            if (y == 0)
                return floorId << 4;
            if (y < 1)
                return 0;
            switch (obstacle) {
            case 1:
                return y <= 4 && (std::abs(x) == 2 || std::abs(z) == 2) ? 16 : 0;
            case 44:
            case 78:
                return y == 1 && (x & 1) ? obstacle << 4 : 0;
            case 171:
                return y == 1 && (z & 1) ? obstacle << 4 : 0;
            case -1:
                return y == 3 ? 16 : 0;
            default:
                return y == 1 ? obstacle << 4 : 0;
            }
        }
        BlockShape Query(int x, int y, int z) const override {
            return LegacyCollision(Raw(x, y, z), x, y, z, [&](int a, int b, int c) {
                return Raw(a, b, c);
            });
        }
    };
    struct Fixture {
        const char* name;
        int floorId, obstacle;
        uint64_t expected;
    };
    constexpr Fixture fixtures[] = {
        {"stone", 1, 0, 0x2190488e1ced3b53ULL},
        {"ice", 79, 0, 0xe1b5b10bf7a3b474ULL},
        {"slime", 165, 0, 0x98b53a24836e3d0fULL},
        {"soul sand", 88, 0, 0x690fc89f0007a271ULL},
        {"walls", 1, 1, 0x8f8bc0338df50e93ULL},
        {"slabs", 1, 44, 0x55956603c1623e27ULL},
        {"web", 1, 30, 0xced3dc40892c5951ULL},
        {"water", 1, 9, 0xa0b36ee8229a13c0ULL},
        {"lava", 1, 11, 0xf9f167935b0febbbULL},
        {"carpet", 1, 171, 0x16fa3f31fcbc6318ULL},
        {"one snow layer", 1, 78, 0x2190488e1ced3b53ULL},
        {"low ceiling", 1, -1, 0xc728beb2285579ccULL},
    };
    for (const auto& fixture : fixtures) {
        Course course;
        course.floorId = fixture.floorId;
        course.obstacle = fixture.obstacle;
        auto state = Player();
        MovementEncoder encoder;
        MovementAttribute speed;
        uint64_t trace = 14695981039346656037ULL;
        const auto record = [&](uint64_t value) {
            trace = (trace ^ value) * 1099511628211ULL;
        };
        PositionLook pose;
        for (int tick = 0; tick < 1065; ++tick) {
            // Hold the final pose for 65 more reports to cover stationary position refreshes.
            if (tick < 1000) {
                Controls input;
                input.sprint = tick % 41 < 27;
                speed.SetSprinting(input.sprint);
                input.speed = speed.Speed();
                state.yaw = tick * 17.125f - 380;
                input.strafe = tick % 3 - 1;
                input.forward = tick % 17 < 14 ? 1 : 0;
                input.jump = tick % 19 < 7;
                if (tick % 71 == 17)
                    ApplyVelocity(state, {-.312625, .375125, .431125}, false);
                if (tick % 97 == 33)
                    ApplyVelocity(state, {.012f, .167f, -.111f}, true);
                tick189(state, input, course);
                for (double value : {state.x, state.y, state.z, state.vx, state.vy, state.vz})
                    record(std::bit_cast<uint64_t>(value));
                record(state.onGround);
                pose = {{state.x, state.y, state.z}, state.yaw, static_cast<float>(tick % 120 - 60)};
            }
            Writer packet;
            record(encoder.Encode(pose, state.onGround, packet));
            for (auto byte : packet.bytes)
                record(byte);
        }
        EXPECT_EQ(trace, fixture.expected) << fixture.name;
    }
}

TEST(JavaPhysics, SlowMotionCutoffDependsOnTheVersion) {
    Terrain world;
    auto modern = Player();
    modern.vx = 0.004;
    auto legacy = modern;
    Controls controls;
    tick189(legacy, controls, world);

    tick1201(modern, controls, {}, world);

    EXPECT_EQ(legacy.x, 0.5) << "version-specific horizontal velocity cutoff";
    EXPECT_GT(modern.x, 0.5);
}

TEST(JavaPhysics, VelocityPacketsChangeOnlyMotion) {
    Walker motion = Player();
    motion.cooldown = JumpCooldown{4};
    ApplyVelocity(motion, {-0.25, 0.5, 0.125}, false);
    EXPECT_EQ(motion.vx, -0.25) << "S12 replaces all three motion axes without touching contacts";
    EXPECT_EQ(motion.vy, 0.5);
    EXPECT_EQ(motion.vz, 0.125);
    EXPECT_TRUE(motion.onGround);
    EXPECT_EQ(motion.cooldown->ticks, 4);
    ApplyVelocity(motion, {0.125, 0.25, -0.5}, true);
    EXPECT_EQ(motion.vx, -0.125) << "S27 adds explosion motion to preceding S12";
    EXPECT_EQ(motion.vy, 0.75);
    EXPECT_EQ(motion.vz, -0.375);
    bool sprint = true;
    int duration = 347;
    rig::attack(motion, sprint, duration);
    EXPECT_EQ(motion.vx, -0.125 * 0.6)
        << "knockback attack slows only horizontal motion and resets sprint timer";
    EXPECT_EQ(motion.vz, -0.375 * 0.6);
    EXPECT_EQ(motion.vy, 0.75);
    EXPECT_FALSE(sprint);
    EXPECT_FALSE(duration);
    ApplyPositionCorrection(motion, 10, 20, 30, 2);
    EXPECT_EQ(motion.vx, 0) << "S08 resets absolute axes but preserves relative velocity";
    EXPECT_EQ(motion.vy, 0.75);
    EXPECT_EQ(motion.vz, 0);
    EXPECT_EQ(motion.cooldown->ticks, 4);
    PositionLook p{{1234567.1234, 63.0, -1234567.5678}, 43200.0f, 90.0f, 0};
    EXPECT_TRUE(ValidPositionLook(p)) << "Java keeps double position and unwrapped yaw";
    p.position[0] = std::numeric_limits<double>::infinity();
    EXPECT_FALSE(ValidPositionLook(p)) << "reject nonfinite Java coordinate";
}

TEST(JavaPhysics, TickClockCatchesUp) {
    double remainder = 0;
    EXPECT_EQ(AdvanceTickClock(remainder, .25), 5) << "five ticks after a 250 ms stall";
    EXPECT_LT(std::abs(remainder), 1e-10);
    EXPECT_EQ(AdvanceTickClock(remainder, .475), 9) << "nine ticks with half a tick retained";
    EXPECT_NEAR(remainder, .025, 1e-10);
    EXPECT_EQ(AdvanceTickClock(remainder, .025), 1) << "fractional tick carried over";
    EXPECT_LT(std::abs(remainder), 1e-10);
    EXPECT_EQ(AdvanceTickClock(remainder, .825), 10) << "vanilla ten-tick catch-up cap";
    EXPECT_NEAR(remainder, .025, 1e-10);
    EXPECT_EQ(AdvanceTickClock(remainder, 5), 10) << "long stalls discard whole excess ticks";
    EXPECT_NEAR(remainder, .025, 1e-10);
    EXPECT_EQ(AdvanceTickClock(remainder, -1), 0) << "negative elapsed time ignored";
    EXPECT_NEAR(remainder, .025, 1e-10);
}

TEST(JavaPhysics, TrigonometryCastsLikeJava) {
    EXPECT_EQ(TrigIndex(std::numeric_limits<float>::infinity()), 65535)
        << "Java saturated float-to-int casts";
    EXPECT_EQ(TrigIndex(-std::numeric_limits<float>::infinity()), 0);
    EXPECT_EQ(TrigIndex(std::numeric_limits<float>::quiet_NaN()), 0) << "Java NaN conversion and truncation";
    EXPECT_EQ(TrigIndex(-1.9f), 65535);
}

TEST(JavaPhysics, WaterFallsAlongSolidMaterial) {
    Terrain w;
    w.blocks[{1, 2, 0}] = 79 * 16;
    EXPECT_EQ(WaterFlow(w, 0, 2, 0, 8).y, 0) << "ordinary ice does not pull falling water downward";
    w.blocks[{1, 2, 0}] = 16;
    EXPECT_EQ(WaterFlow(w, 0, 2, 0, 8).y, -1) << "stone wall pulls falling water downward";
    w.blocks.clear();
    w.blocks[{1, 3, 0}] = 65 * 16 + 2;
    EXPECT_EQ(WaterFlow(w, 0, 2, 0, 8).y, 0) << "ladder collision geometry is not solid material";
    w.blocks[{1, 3, 0}] = 63 * 16;
    EXPECT_EQ(WaterFlow(w, 0, 2, 0, 8).y, -1)
        << "solid-material sign triggers downward flow even without collision";
}

TEST(JavaPhysics, WorldHeightIsBounded) {
    Terrain w;
    w.blocks.clear();
    w.blocks[{0, 255, 0}] = 16;
    w.blocks[{0, 4095, 0}] = 16;
    TickBlocks bounded(&w);
    EXPECT_FALSE(bounded.Query(0, 255, 0).isAir) << "Java world height bounds";
    EXPECT_TRUE(bounded.Query(0, -1, 0).isAir);
    EXPECT_TRUE(bounded.Query(0, 4095, 0).isAir);
}

TEST(JavaPhysics, PushesOutOfNormalCubesOnly) {
    Terrain w;
    w.blocks.clear();
    auto s = Player(.9);
    w.blocks[{1, 1, 0}] = 16;
    escape189(s, w);
    EXPECT_EQ(s.vx, -double(.1f)) << "stone overlap pushes west";
    EXPECT_EQ(s.vz, 0);
    s = Player(.9);
    w.blocks[{1, 1, 0}] = 20 * 16;
    escape189(s, w);
    EXPECT_EQ(s.vx, 0) << "glass has a collision box but is not a normal cube";
    EXPECT_EQ(s.vz, 0);
    s = Player(.9);
    w.blocks[{1, 2, 0}] = 16;
    escape189(s, w);
    EXPECT_EQ(s.vx, -double(.1f)) << "head obstruction is also tested";
    w.blocks.clear();
}

TEST(JavaPhysics, NormalCubesAndSolidMaterials) {
    EXPECT_TRUE(NormalCube(1)) << "normal cube predicates";
    EXPECT_TRUE(NormalCube(166));
    EXPECT_TRUE(NormalCube(174));
    EXPECT_FALSE(NormalCube(20));
    EXPECT_FALSE(NormalCube(46));
    EXPECT_FALSE(NormalCube(152));
    EXPECT_TRUE(SolidMaterial(63)) << "material is independent of collision geometry";
    EXPECT_TRUE(SolidMaterial(70));
    EXPECT_FALSE(SolidMaterial(65));
    EXPECT_FALSE(SolidMaterial(171));
}

TEST(JavaPhysics, AirSpeedFollowsThePreviousSprint) {
    Terrain w;
    auto s = Player(.9);

    s = Player();
    s.onGround = false;
    s.y = 10;
    s.vx = s.vy = s.vz = 0;
    Controls c;
    c.forward = 1;
    c.sprint = true;
    tick189(s, c, w);
    EXPECT_NEAR(s.z, (.5 + double(.98f * .02f)), 1e-12)
        << "first sprint air tick uses old jump movement factor";
    const double oldZ = s.z, oldVz = s.vz;
    c.sprint = false;
    tick189(s, c, w);
    EXPECT_NEAR(s.z, (oldZ + oldVz + double(.98f * static_cast<float>(double(.02f) + double(.02f) * .3))),
                1e-12)
        << "first non-sprint air tick uses previous sprint factor";
    EXPECT_EQ(s.airSpeed.value, .02f) << "air speed returns to walk factor";
}

TEST(JavaPhysics, UnloadedChunksAreNotSolid) {
    Terrain w;
    auto s = Player(.9);
    Controls c;

    s = Player(15.5, 10, .5);
    s.onGround = false;
    s.vx = 1;
    s.vy = .2;
    w.limited = true;
    c = {};
    w.blocks[{16, 10, 0}] = 16;
    tick189(s, c, w);
    EXPECT_GT(s.x, 16) << "unloaded destination is not a solid barrier and uses unloaded gravity";
    EXPECT_EQ(s.vy, -.1 * double(.98f));
    EXPECT_FALSE(w.CollisionColumnPresent(16, 0)) << "column missing";
    w.limited = false;
    w.blocks.clear();
}

TEST(JavaPhysics, CorrectionKeepsFlagsAndTimers) {
    auto s = Player(.9);

    s = Player();
    s.vx = .312625;
    s.vy = -.091375;
    s.vz = -.431125;
    s.horizontalCollision = true;
    s.verticalCollision = true;
    s.stuck = JavaStuckInBlock{0.25f, 0.05f};
    s.fallDistance = 7;
    s.cooldown = JumpCooldown{8};
    s.hasBox = true;
    ApplyPositionCorrection(s, 12, 8, 7, 1 | 4);
    EXPECT_EQ(s.x, 12) << "S08 changes position and reconstructs box";
    EXPECT_EQ(s.y, 8);
    EXPECT_EQ(s.z, 7);
    EXPECT_FALSE(s.hasBox);
    EXPECT_EQ(s.vx, .312625) << "S08 resets absolute velocity axes only";
    EXPECT_EQ(s.vy, 0);
    EXPECT_EQ(s.vz, -.431125);
    EXPECT_TRUE(s.onGround) << "S08 preserves movement flags and timers";
    EXPECT_TRUE(s.horizontalCollision);
    EXPECT_TRUE(s.verticalCollision);
    EXPECT_TRUE(s.stuck);
    EXPECT_EQ(s.fallDistance, 7);
    EXPECT_EQ(s.cooldown->ticks, 8);
    ApplyPositionCorrection(s, 2, 3, 4, 0);
    EXPECT_EQ(s.vx, 0) << "absolute correction clears motion";
    EXPECT_EQ(s.vy, 0);
    EXPECT_EQ(s.vz, 0);
}

TEST(JavaPhysics, WireVelocityIsSigned) {
    EXPECT_EQ(WireVelocity(1), 1.0 / 8000) << "S12 signed velocity decoding";
    EXPECT_EQ(WireVelocity(65535), -1.0 / 8000);
    EXPECT_EQ(WireVelocity(32768), -32768.0 / 8000);
    EXPECT_NE(WireVelocity(137), double(float(WireVelocity(137)))) << "S12 motion is not rounded to float";
}

TEST(JavaPhysics, SprintModifiesTheSpeedAttribute) {
    MovementAttribute attr;
    attr.withoutSprint = .1234567890123;
    attr.SetSprinting(true);
    EXPECT_EQ(attr.Speed(), float(.1234567890123 * 1.300000011920929))
        << "movement modifier before float conversion";
    attr.SetSprinting(false);
    EXPECT_EQ(attr.Speed(), float(.1234567890123)) << "remove sprint modifier";
    attr = {2000, 1};
    EXPECT_EQ(attr.Speed(), 1024.f) << "vanilla speed attribute limit";
}

TEST(JavaPhysics, CurrentPushesOnceWhenEnteringWater) {
    Terrain w;
    auto s = Player(.9);

    // Vec3.normalize rounds the length to float before division.
    const auto diagonal = Normalize({1, 0, 1});
    EXPECT_EQ(diagonal.x, 1.0 / double(float(std::sqrt(2.0))))
        << "Java water current normalization precision";
    EXPECT_EQ(diagonal.z, diagonal.x);
    w.blocks.clear();
    w.ground = false;
    w.blocks[{1, 1, 0}] = 8 * 16;
    w.blocks[{2, 1, 0}] = 8 * 16 + 3;
    s = Player();
    s.onGround = false;
    s.vx = .45;
    s.vy = 0;
    s.fallDistance = 9;
    EXPECT_FALSE(sense189(s, w).water) << "player starts outside flowing water";
    move189(s, w, s.vx, 0, 0, false, false);
    EXPECT_TRUE(s.inWater) << "entering water applies current immediately";
    EXPECT_EQ(s.fallDistance, 0);
    EXPECT_NEAR(s.vx, (.45 + .014), 1e-15);
    const double enteredVx = s.vx;
    move189(s, w, 0, 0, 0, false, false);
    EXPECT_EQ(s.vx, enteredVx) << "already-wet player does not receive current twice during one move";
    s = Player();
    s.onGround = false;
    s.vx = .45;
    s.vy = 0;
    s.fallDistance = 9;
    move189(s, w, s.vx, 0, 0, false, false, true);
    EXPECT_TRUE(s.inWater) << "flight enters water without current push";
    EXPECT_EQ(s.vx, .45);
    EXPECT_EQ(s.fallDistance, 0);
}

TEST(JavaPhysics, FallDistanceSubtractsDoubles) {
    Terrain w;
    auto s = Player(.9);
    w.ground = false;
    w.blocks.clear();
    s = Player(.5, 10, .5);
    s.onGround = false;
    s.fallDistance = 1;
    move189(s, w, 0, -(0x1p-24 + 0x1p-50), 0, false, false);
    EXPECT_EQ(s.fallDistance, std::nextafter(1.0f, 2.0f))
        << "fall distance subtracts double before rounding float";
}

TEST(JavaPhysics, SpectatorsIgnoreLadders) {
    Terrain w;
    auto s = Player(.9);
    Controls c;
    w.ground = false;
    w.blocks[{0, 10, 0}] = 65 * 16 + 2;
    s = Player(.5, 10, .5);
    s.onGround = false;
    s.vx = .4;
    s.vy = -.4;
    c = {};
    c.flying = true;
    c.noClip = true;
    tick189(s, c, w);
    EXPECT_FALSE(s.onClimbable) << "spectator passes through ladder without climb velocity cap";
    EXPECT_NEAR(s.x, .9, 1e-12);
    EXPECT_NEAR(s.y, 9.6, 1e-12);
    s = Player(.5, 10, .5);
    s.onGround = false;
    s.vx = .4;
    s.vy = -.4;
    c.noClip = false;
    tick189(s, c, w);
    EXPECT_TRUE(s.onClimbable) << "ordinary flight retains ladder velocity clamp";
    EXPECT_NEAR(s.x, (.5 + double(.15f)), 1e-12);
    EXPECT_NEAR(s.y, 9.85, 1e-12);
}

TEST(JavaPhysics, WorldBorderKeepsPlayersOutside) {
    Terrain w;
    w.ground = false;
    w.blocks.clear();
    Walker borderPlayer = Player(21.5, 64, -5);
    BorderBounds limits{0, -20, 20, 0, true};
    const std::vector<Box> nobody;
    const auto borderIsOpen = [&] {
        const BorderedWorld world(w, limits, borderPlayer.x, borderPlayer.z, borderPlayer.side.outside,
                                  nobody);
        return world.CollisionQuery(20, 64, -5).Empty();
    };
    EXPECT_TRUE(borderIsOpen()) << "border marks player outside beyond one-block margin";
    EXPECT_TRUE(borderPlayer.side.outside);
    borderPlayer.x = 19.5;
    EXPECT_TRUE(borderIsOpen()) << "outside player stays outside near inner edge";
    borderPlayer.x = 18.5;
    EXPECT_FALSE(borderIsOpen()) << "border collision restored after inward margin";
    EXPECT_FALSE(borderPlayer.side.outside);
    borderPlayer.x = 20.5;
    EXPECT_FALSE(borderIsOpen()) << "inside player remains inside near outer edge";
    EXPECT_FALSE(borderPlayer.side.outside);
    ApplyPositionCorrection(borderPlayer, 21.5, 64, -5, 0);
    EXPECT_FALSE(borderPlayer.side.outside)
        << "position correction preserves border hysteresis until collision query";
    EXPECT_TRUE(borderIsOpen()) << "border state updates at next collision query";
    EXPECT_TRUE(borderPlayer.side.outside);
}

TEST(JavaPhysics, SprintJumpsStayInsideTheWalls) {
    Terrain w;
    auto s = Player(.9);
    Controls c;
    w.ground = true;

    // Repeatedly jump into walls and the inside corner with sprint held. Use
    // exact AABB faces and assert wall-axis motion, collision, and sprint state.
    w.walls = true;
    int contacts = 0, landings = 0, jumps = 0, stops = 0;
    s = Player();
    bool sprint = false;
    int duration = 0, tap = 0;
    for (int i = 0; i < 240; ++i) {
        const bool wall = s.horizontalCollision, wasGround = s.onGround;
        sprint189(sprint, duration, tap, false, i != 0, 1, s.onGround, wall, true, true, false, false);
        if (wall) {
            EXPECT_FALSE(sprint) << "wall collision cancels sprint on next tick";
            ++stops;
        }
        c = {};
        c.forward = 1;
        c.jump = true;
        c.sprint = sprint;
        c.speed = sprint ? float(double(.1f) * 1.300000011920929) : .1f;
        s.yaw = i < 80 ? -45.f : i < 160 ? 0.f : -90.f;
        if (tick189(s, c, w))
            ++jumps;
        if (!wasGround && s.onGround)
            ++landings;
        auto b = Body(s);
        EXPECT_LE(b.x1, 2) << "no wall, corner or floor penetration";
        EXPECT_LE(b.z1, 5);
        EXPECT_GE(b.y0, 1);
        if (s.horizontalCollisionX) {
            EXPECT_EQ(s.vx, 0) << "wall clips X motion";
            ++contacts;
        }
        if (s.horizontalCollisionZ) {
            EXPECT_EQ(s.vz, 0) << "wall clips Z motion";
            ++contacts;
        }
    }
    EXPECT_GT(contacts, 100) << "repeated sprint-jump wall scenario exercised";
    EXPECT_GT(stops, 50);
    EXPECT_GT(jumps, 10);
    EXPECT_GT(landings, 10);
}

TEST(JavaPhysics, OnlyBoatsAreSolid) {
    // No artificial living entity or minecart push. Boat remains collidable.
    for (auto type : {"minecraft:player", "minecraft:zombie", "minecraft:armor_stand", "minecraft:minecart"})
        EXPECT_FALSE(SolidEntityBox(type, 1, 1, 1)) << "ordinary entities have no client solid box";
    EXPECT_TRUE(SolidEntityBox("minecraft:boat", 1, 1, 1).has_value()) << "boats keep their solid box";
}
