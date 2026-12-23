#include "../PlayerRig.hpp"
#include "world/movement/java/1.12.2/Boat.hpp"
#include "world/movement/java/1.12.2/Collision.hpp"
#include "network/java/1.12.2/Java1122Wire.hpp"

#include <cstdlib>
#include <iostream>
#include <map>

using namespace perlin::physics;
namespace v = perlin::physics::java1122;
namespace j = perlin::java;
namespace wire = perlin::java::v1122;
using perlin::movement::RowedBoat;
using rig::row1122;
static unsigned checks = 0;
static void Check(bool value, const char* what) {
    ++checks;
    if (!value) {
        std::cerr << "FAIL: " << what << '\n';
        std::exit(1);
    }
}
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
int main() {
    for (unsigned keys = 0; keys < 16; ++keys) {
        perlin::movement::JavaVehicle::Steering c{bool(keys & 1), bool(keys & 2), bool(keys & 4),
                                                  bool(keys & 8)};
        const auto paddle = c.paddles();
        Check(paddle[0] == (c.forward || (c.right && !c.left)), "left paddle truth table");
        Check(paddle[1] == (c.forward || (c.left && !c.right)), "right paddle truth table");
        auto packet = wire::BoatPaddles(paddle[0], paddle[1]);
        Check(wire::ValidateServerbound(uint32_t(packet.id), packet.body.bytes), "valid paddles packet");
    }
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
    Check(boat.velocity.z == double(.04f) && boat.velocity.y == -double(.04f), "first forward tick");
    row1122(boat, world, {.forward = true});
    Check(boat.velocity.z == double(.04f) * double(.9f) + double(.04f), "drag precedes rowing");
    RowedBoat turn;
    row1122(turn, world, {.left = true});
    Check(turn.yaw == -1 && turn.turn == -1 && turn.velocity.x > 0 && turn.velocity.z > 0,
          "left turn acceleration");
    RowedBoat back;
    row1122(back, world, {.back = true});
    Check(back.velocity.z == -double(.005f), "reverse acceleration");
    flood(0);
    RowedBoat submerged;
    submerged.medium = v::BoatMedium::Submerged;
    submerged.velocity.z = 1;
    row1122(submerged, world);
    Check(submerged.velocity.z == double(.45f), "submerged drag");
    Check(std::abs(submerged.velocity.y - (-double(.04f) + double(.01f) * .06153846016296973) * .75) < 1e-12,
          "submerged buoyancy");
    flood(1);
    RowedBoat flowing;
    flowing.medium = v::BoatMedium::FlowingWater;
    row1122(flowing, world);
    Check(flowing.velocity.y == -.0007, "flowing water gravity");
    world.blocks.clear();
    boat = {};
    boat.position = {.5, 1, .5};
    for (int x = -2; x <= 2; ++x)
        for (int z = -2; z <= 2; ++z)
            world.blocks[{x, 0, z}] = 79 << 4;
    auto land = v::SenseBoat(boat.hull(), world);
    Check(land.medium == v::BoatMedium::Land && std::abs(land.slipperiness - .98f) < 1e-6f, "ice friction");
    boat.velocity.z = .2;
    row1122(boat, world);
    Check(boat.onGround && boat.position.y == 1 && boat.velocity.y == 0, "land collision and gravity");
    world.blocks[{0, 1, 1}] = 1 << 4;
    boat.position.x = .5;
    boat.position.z = -.2;
    boat.velocity.z = 1;
    row1122(boat, world);
    Check(boat.hull().z1 <= 1 && boat.velocity.z == 0, "boat cannot step through wall");
    world.blocks.clear();
    boat = {};
    boat.position = {.5, .5, .5};
    world.blocks[{0, 0, 0}] = 9 << 4;
    auto water = v::SenseBoat(boat.hull(), world);
    Check(water.medium == v::BoatMedium::Water && water.surface > boat.position.y, "surface water contact");
    boat.position.y = .1;
    Check(v::SenseBoat(boat.hull(), world).medium == v::BoatMedium::Submerged, "under source water");
    world.blocks[{0, 0, 0}] = (9 << 4) | 1;
    Check(v::SenseBoat(boat.hull(), world).medium == v::BoatMedium::FlowingWater, "under flowing water");
    world.blocks[{0, 1, 0}] = 9 << 4;
    Check(v::BoatWaterHeight(world, 0, 0, 0, world.Query(0, 0, 0)) != 1.f,
          "nonzero water level remains partial");
    world.blocks[{0, 0, 0}] = 9 << 4;
    Check(v::BoatWaterHeight(world, 0, 0, 0, world.Query(0, 0, 0)) == 1.f,
          "stacked source water full height");
    boat.position.y = .8;
    boat.medium = v::BoatMedium::Air;
    boat.fallSpeed = -1.2;
    const double entry = v::BoatWaterLevelAbove(boat.hull(), boat.fallSpeed, world);
    row1122(boat, world);
    Check(boat.position.y == entry - v::kBoatHeight + .101 && boat.medium == v::BoatMedium::Water,
          "water entry scans surface and resets vertical velocity");
    world.blocks.clear();
    world.blocks[{0, 0, 0}] = 111 << 4;
    const Box pad{0, 0, 0, 1, 1, 1};
    Check(java189::Collision(world, pad).size() == 1, "players collide with lily pads");
    Check(java189::Collision(world, pad, true).empty(), "boat ignores lily pad collision");
    Check(world.Query(0, 0, 0).boxes[0].y1 == .09375, "1.12 lily pad thickness");
    const auto first = v::BoatSeat({10, 64, 20}, 0, 0, 2), second = v::BoatSeat({10, 64, 20}, 0, 1, 2);
    Check(first[2] > 20 && second[2] < 20, "two rider positions separated");
    Check(first[1] == 64 + double(float(-.1 - .35)), "player mounted vertical offset");
    auto p = wire::VehiclePosition({{12.125, 64.03125, -8.75}, 321.5f, -10.25f});
    Check(p.id == wire::Serverbound::VehicleMove && p.body.bytes.size() == 32, "vehicle packet layout");
    Check(wire::ValidateServerbound(uint32_t(p.id), p.body.bytes), "vehicle packet validates");
    j::Reader r{p.body.bytes};
    Check(r.F64() == 12.125 && r.F64() == 64.03125 && r.F64() == -8.75, "double coordinates preserved");
    Check(r.F32() == 321.5f && r.F32() == -10.25f && r.Remaining() == 0, "vehicle rotation exact");
    for (size_t n = 0; n < p.body.bytes.size(); ++n)
        Check(!wire::ValidateServerbound(uint32_t(p.id), std::span(p.body.bytes).first(n)),
              "reject truncated vehicle packet");
    std::cout << "java1122_boat_selftest: " << checks << " checks passed\n";
}
