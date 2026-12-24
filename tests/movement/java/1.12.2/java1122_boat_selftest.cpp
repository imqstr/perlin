#include "../PlayerRig.hpp"
#include "world/movement/java/1.12.2/Boat.hpp"
#include "world/movement/java/1.12.2/Collision.hpp"
#include "network/java/1.12.2/Java1122Wire.hpp"

#include <gtest/gtest.h>
#include <cstdlib>
#include <map>

using namespace perlin::physics;
using perlin::movement::RowedBoat;
using rig::row1122;
namespace {
    namespace v = perlin::physics::java1122;
    namespace j = perlin::java;
    namespace wire = perlin::java::v1122;

    struct Terrain final : World {
        std::map<std::array<int, 3>, uint16_t> blocks;
        uint16_t Raw(int x, int y, int z) const {
            auto it = blocks.find({x, y, z});
            return it == blocks.end() ? 0 : it->second;
        }
        BlockShape Query(int x, int y, int z) const override {
            return v::Collision(Raw(x, y, z), x, y, z, [&](int a, int b, int c) {
                return Raw(a, b, c);
            });
        }
    };
}
TEST(Java1122Boat, PaddlesFollowTheKeys) {
    for (unsigned keys = 0; keys < 16; ++keys) {
        perlin::movement::JavaVehicle::Steering c{bool(keys & 1), bool(keys & 2), bool(keys & 4),
                                                  bool(keys & 8)};
        const auto paddle = c.paddles();
        EXPECT_EQ(paddle[0], (c.forward || (c.right && !c.left))) << "left paddle truth table";
        EXPECT_EQ(paddle[1], (c.forward || (c.left && !c.right))) << "right paddle truth table";
        auto packet = wire::BoatPaddles(paddle[0], paddle[1]);
        EXPECT_TRUE(wire::ValidateServerbound(uint32_t(packet.id), packet.body.bytes))
            << "valid paddles packet";
    }
}

TEST(Java1122Boat, RowingAndMedia) {
    Terrain world;
    const auto flood = [&](int level) {
        for (int x = -1; x <= 1; ++x)
            for (int y = 0; y <= 1; ++y)
                for (int z = -1; z <= 1; ++z)
                    world.blocks[{x, y, z}] = uint16_t((9 << 4) | level);
    };
    RowedBoat boat;
    boat.position.y = 100;
    row1122(boat, world, {.forward = true});
    EXPECT_EQ(boat.velocity.z, double(.04f)) << "first forward tick";
    EXPECT_EQ(boat.velocity.y, -double(.04f));
    row1122(boat, world, {.forward = true});
    EXPECT_EQ(boat.velocity.z, double(.04f) * double(.9f) + double(.04f)) << "drag precedes rowing";
    RowedBoat turn;
    row1122(turn, world, {.left = true});
    EXPECT_EQ(turn.yaw, -1) << "left turn acceleration";
    EXPECT_EQ(turn.turn, -1);
    EXPECT_GT(turn.velocity.x, 0);
    EXPECT_GT(turn.velocity.z, 0);
    RowedBoat back;
    row1122(back, world, {.back = true});
    EXPECT_EQ(back.velocity.z, -double(.005f)) << "reverse acceleration";
    flood(0);
    RowedBoat submerged;
    submerged.medium = v::BoatMedium::Submerged;
    submerged.velocity.z = 1;
    row1122(submerged, world);
    EXPECT_EQ(submerged.velocity.z, double(.45f)) << "submerged drag";
    EXPECT_NEAR(submerged.velocity.y, (-double(.04f) + double(.01f) * .06153846016296973) * .75, 1e-12)
        << "submerged buoyancy";
    flood(1);
    RowedBoat flowing;
    flowing.medium = v::BoatMedium::FlowingWater;
    row1122(flowing, world);
    EXPECT_EQ(flowing.velocity.y, -.0007) << "flowing water gravity";
}

TEST(Java1122Boat, LandsOnIceAndStopsAtWalls) {
    RowedBoat boat;
    Terrain world;
    boat.position = {.5, 1, .5};
    for (int x = -2; x <= 2; ++x)
        for (int z = -2; z <= 2; ++z)
            world.blocks[{x, 0, z}] = 79 << 4;
    auto land = v::SenseBoat(boat.hull(), world);
    EXPECT_EQ(land.medium, v::BoatMedium::Land) << "ice friction";
    EXPECT_NEAR(land.slipperiness, .98f, 1e-6f);
    boat.velocity.z = .2;
    row1122(boat, world);
    EXPECT_TRUE(boat.onGround) << "land collision and gravity";
    EXPECT_EQ(boat.position.y, 1);
    EXPECT_EQ(boat.velocity.y, 0);
    world.blocks[{0, 1, 1}] = 1 << 4;
    boat.position.x = .5;
    boat.position.z = -.2;
    boat.velocity.z = 1;
    row1122(boat, world);
    EXPECT_LE(boat.hull().z1, 1) << "boat cannot step through wall";
    EXPECT_EQ(boat.velocity.z, 0);
}

TEST(Java1122Boat, FloatsInWater) {
    RowedBoat boat;
    Terrain world;
    boat.position = {.5, .5, .5};
    world.blocks[{0, 0, 0}] = 9 << 4;
    auto water = v::SenseBoat(boat.hull(), world);
    EXPECT_EQ(water.medium, v::BoatMedium::Water) << "surface water contact";
    EXPECT_GT(water.surface, boat.position.y);
    boat.position.y = .1;
    EXPECT_EQ(v::SenseBoat(boat.hull(), world).medium, v::BoatMedium::Submerged) << "under source water";
    world.blocks[{0, 0, 0}] = (9 << 4) | 1;
    EXPECT_EQ(v::SenseBoat(boat.hull(), world).medium, v::BoatMedium::FlowingWater) << "under flowing water";
    world.blocks[{0, 1, 0}] = 9 << 4;
    EXPECT_NE(v::BoatWaterHeight(world, 0, 0, 0, world.Query(0, 0, 0)), 1.f)
        << "nonzero water level remains partial";
    world.blocks[{0, 0, 0}] = 9 << 4;
    EXPECT_EQ(v::BoatWaterHeight(world, 0, 0, 0, world.Query(0, 0, 0)), 1.f)
        << "stacked source water full height";
    boat.position.y = .8;
    boat.medium = v::BoatMedium::Air;
    boat.fallSpeed = -1.2;
    const double entry = v::BoatWaterLevelAbove(boat.hull(), boat.fallSpeed, world);
    row1122(boat, world);
    EXPECT_EQ(boat.position.y, entry - v::kBoatHeight + .101)
        << "water entry scans surface and resets vertical velocity";
    EXPECT_EQ(boat.medium, v::BoatMedium::Water);
}

TEST(Java1122Boat, LilyPadsStopPlayersOnly) {
    Terrain world;
    world.blocks[{0, 0, 0}] = 111 << 4;
    const Box pad{0, 0, 0, 1, 1, 1};
    EXPECT_EQ(java189::Collision(world, pad).size(), 1) << "players collide with lily pads";
    EXPECT_TRUE(java189::Collision(world, pad, true).empty()) << "boat ignores lily pad collision";
    EXPECT_EQ(world.Query(0, 0, 0).boxes[0].y1, .09375) << "1.12 lily pad thickness";
}

TEST(Java1122Boat, SeatsTwoRiders) {
    const auto first = v::BoatSeat({10, 64, 20}, 0, 0, 2), second = v::BoatSeat({10, 64, 20}, 0, 1, 2);
    EXPECT_GT(first[2], 20) << "two rider positions separated";
    EXPECT_LT(second[2], 20);
    EXPECT_EQ(first[1], 64 + double(float(-.1 - .35))) << "player mounted vertical offset";
}

TEST(Java1122Boat, VehiclePacket) {
    auto p = wire::VehiclePosition({{12.125, 64.03125, -8.75}, 321.5f, -10.25f});
    EXPECT_EQ(p.id, wire::Serverbound::VehicleMove) << "vehicle packet layout";
    EXPECT_EQ(p.body.bytes.size(), 32);
    EXPECT_TRUE(wire::ValidateServerbound(uint32_t(p.id), p.body.bytes)) << "vehicle packet validates";
    j::Reader r{p.body.bytes};
    EXPECT_EQ(r.F64(), 12.125) << "double coordinates preserved";
    EXPECT_EQ(r.F64(), 64.03125);
    EXPECT_EQ(r.F64(), -8.75);
    EXPECT_EQ(r.F32(), 321.5f) << "vehicle rotation exact";
    EXPECT_EQ(r.F32(), -10.25f);
    EXPECT_EQ(r.Remaining(), 0);
    for (size_t n = 0; n < p.body.bytes.size(); ++n)
        EXPECT_FALSE(wire::ValidateServerbound(uint32_t(p.id), std::span(p.body.bytes).first(n)))
            << "reject truncated vehicle packet";
}
