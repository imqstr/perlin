#include "server/blocks/Redstone.hpp"
#include "server/level/WorldClock.hpp"
#include "world/level/block/BlockCatalog.hpp"
#include "world/level/block/Blocks.hpp"
#include "world/level/block/PistonArm.hpp"
#include "world/level/chunk/Chunk.hpp"
#include "util/Nbt.hpp"

#include <cstdio>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <utility>

using namespace perlin::server;
namespace nbt = perlin::nbt;
using perlin::BlockRegistry;
using perlin::StateList;
using perlin::BlockNetworkHash;
static int failures = 0;
#define CHECK(x)                                                                                             \
    do {                                                                                                     \
        if (!(x)) {                                                                                          \
            std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #x);                                        \
            ++failures;                                                                                      \
        }                                                                                                    \
    } while (0)

namespace {
    // Blocks in memory. Writing one tells the circuits, as the server does.
    struct TestBlocks final : BlockWorld {
        std::map<BlockPos, uint16_t> world;
        std::optional<BlockPos> unavailable;
        std::function<void(const BlockChange&)> changed;

        std::optional<uint16_t> Read(const BlockPos& at) const override {
            if (unavailable == at)
                return std::nullopt;
            const auto it = world.find(at);
            return it == world.end() ? BlockRegistry::kAir : it->second;
        }
        uint16_t ReadLiquid(const BlockPos&) const override {
            return BlockRegistry::kAir;
        }
        void Write(const BlockPos& at, uint16_t block, BlockWrite = BlockWrite::Neighbours) override {
            const uint16_t before = std::exchange(world[at], block);
            changed({at, before, block});
        }
        void WriteLiquid(const BlockPos&, uint16_t) override {}
        void Schedule(BlockTick, const BlockPos&, int) override {}
    };
}

int main(int argc, char** argv) {
    const std::string data = argc > 1 ? argv[1] : "data";
    auto& catalog = BlockCatalog::Instance();
    auto& registry = BlockRegistry::Instance();
    std::string error;
    CHECK(catalog.Load(data, error));
    if (failures)
        return 1;
    using Pos = BlockPos;
    TestBlocks blocks;
    WorldClock clock;
    std::map<Pos, int> analog;
    auto& world = blocks.world;
    auto& unavailable = blocks.unavailable;
    const auto at = [&](int x, int y = 6, int z = 0, int d = 0) {
        return Pos{d, x, y, z};
    };
    const auto named = [&](const std::string& n) {
        return catalog.DefaultBlock("minecraft:" + n);
    };
    int sounds = 0, primed = 0;
    std::optional<Redstone> circuits;
    const auto restart = [&] {
        world.clear();
        circuits.emplace(blocks, clock,
                         Redstone::Outside{.conducts =
                                               [&](uint16_t b) {
                                                   return registry.Name(b) == "minecraft:stone" ||
                                                          registry.Name(b) == "minecraft:redstone_block";
                                               },
                                           .analog = [&](const Pos& p) -> std::optional<int> {
                                               const auto it = analog.find(p);
                                               return it == analog.end() ? std::nullopt
                                                                         : std::optional(it->second);
                                           },
                                           .movable =
                                               [](const Pos&, uint16_t) {
                                                   return true;
                                               },
                                           .drop = [](const Pos&, uint16_t) {},
                                           .primeTnt =
                                               [&](const Pos& p) {
                                                   CHECK(p == at(20));
                                                   ++primed;
                                                   return true;
                                               },
                                           .opened =
                                               [&](const Pos&, bool) {
                                                   ++sounds;
                                               },
                                           .rang = [](const Pos&) {},
                                           .chestViewers =
                                               [](const Pos&) {
                                                   return 0;
                                               }});
    };
    restart();
    blocks.changed = [&](const BlockChange& change) {
        circuits->OnBlockChanged(change);
    };
    const auto tick = [&](uint64_t now) {
        clock.tick = now;
        circuits->Tick();
    };
    const auto use = [&](const Pos& p, uint64_t now) {
        clock.tick = now;
        return circuits->Use(p);
    };
    const auto blow = [&](const Pos& p, uint64_t now) {
        clock.tick = now;
        return circuits->WindUse(p);
    };
    const auto set = [&](Pos p, uint16_t id) {
        blocks.Write(p, id);
    };
    const auto num = [&](Pos p, const std::string& key) {
        for (const auto& [k, v] : registry.States(world[p]))
            if (k == key) {
                if (const auto* i = std::get_if<int32_t>(&v))
                    return int(*i);
                if (const auto* b = std::get_if<bool>(&v))
                    return int(*b);
            }
        return -1;
    };
    const auto power = [&](Pos p) {
        return num(p, "redstone_signal");
    };
    const auto block = [&](Pos p, const std::string& n) {
        return registry.Name(world[p]) == "minecraft:" + n;
    };
    // Observed against BDS 1.26.65.1 with setblock/testforblock in a flat world.
    set(at(0), named("redstone_block"));
    set(at(1), named("redstone_wire"));
    set(at(2), named("redstone_wire"));
    set(at(3), named("redstone_lamp"));
    tick(1);
    CHECK(power(at(1)) == 15);
    CHECK(power(at(2)) == 14);
    CHECK(block(at(3), "lit_redstone_lamp"));
    set(at(0), 0);
    tick(2);
    CHECK(power(at(1)) == 0);
    CHECK(power(at(2)) == 0);
    tick(6);
    CHECK(block(at(3), "redstone_lamp"));
    // Long loop and removal: stale mutually powered dust must decay to zero, not latch.
    set(at(0), named("redstone_block"));
    for (int x = 1; x <= 17; x++)
        set(at(x), named("redstone_wire"));
    tick(10);
    for (int x = 1; x <= 17; x++)
        CHECK(power(at(x)) == std::max(0, 16 - x));
    for (int x = 1; x <= 5; x++)
        set(at(x, 6, 1), named("redstone_wire"));
    tick(11);
    set(at(0), 0);
    tick(12);
    for (int x = 1; x <= 17; x++)
        CHECK(power(at(x)) == 0);
    for (int x = 1; x <= 5; x++)
        CHECK(power(at(x, 6, 1)) == 0);
    // Lever and button interactions use actual protocol states, not invented hashes.
    set(at(0), named("lever"));
    tick(20);
    CHECK(use(at(0), 20));
    tick(20);
    CHECK(num(at(0), "open_bit") == 1);
    CHECK(power(at(1)) == 15);
    CHECK(use(at(0), 21));
    tick(21);
    CHECK(power(at(1)) == 0);
    set(at(0), named("stone_button"));
    CHECK(use(at(0), 30));
    tick(30);
    CHECK(num(at(0), "button_pressed_bit") == 1);
    CHECK(power(at(1)) == 15);
    tick(49);
    CHECK(num(at(0), "button_pressed_bit") == 1);
    tick(50);
    CHECK(num(at(0), "button_pressed_bit") == 0);
    CHECK(power(at(1)) == 0);
    // No leakage between dimensions.
    set(at(0, 6, 0, 1), named("redstone_block"));
    tick(51);
    CHECK(power(at(1)) == 0);
    // Climb a solid step, then remove the power across it.
    restart();
    set(at(0), named("redstone_block"));
    set(at(1), named("redstone_wire"));
    set(at(2), named("stone"));
    set(at(2, 7), named("redstone_wire"));
    tick(60);
    CHECK(power(at(1)) == 15);
    CHECK(power(at(2, 7)) == 14);
    set(at(0), 0);
    tick(61);
    CHECK(power(at(1)) == 0);
    CHECK(power(at(2, 7)) == 0);
    // BDS uses the cardinal direction for the repeater input. A west-facing state accepts power
    // from x-1 and sends power to x+1. Check the transition delay and direction.
    const auto state = [&](const std::string& name, StateList states) {
        const auto hash = BlockNetworkHash("minecraft:" + name, states);
        CHECK(catalog.KnownHash(hash));
        return catalog.RegistryId(hash);
    };
    restart();
    set(at(0), named("redstone_block"));
    set(at(1), state("unpowered_repeater", {{"locked", false},
                                            {"minecraft:cardinal_direction", std::string("west")},
                                            {"repeater_delay", int32_t(0)}}));
    set(at(2), named("redstone_wire"));
    set(at(1, 6, 1), named("redstone_wire"));
    tick(70);
    CHECK(block(at(1), "unpowered_repeater"));
    tick(71);
    CHECK(power(at(2)) == 0);
    tick(72);
    CHECK(block(at(1), "powered_repeater"));
    CHECK(power(at(2)) == 15);
    CHECK(power(at(1, 6, 1)) == 0);
    set(at(0), 0);
    tick(73);
    tick(75);
    CHECK(block(at(1), "unpowered_repeater"));
    CHECK(power(at(2)) == 0);
    CHECK(use(at(1), 76));
    CHECK(num(at(1), "repeater_delay") == 1);
    set(at(0), named("redstone_block"));
    tick(77);
    tick(80);
    CHECK(block(at(1), "unpowered_repeater"));
    tick(81);
    CHECK(block(at(1), "powered_repeater"));
    // A lever attached to the solid block beneath the redstone torch switches its output off.
    restart();
    set(at(0, 5), named("stone"));
    set(at(0), state("redstone_torch", {{"torch_facing_direction", std::string("top")}}));
    set(at(1, 5), state("lever", {{"lever_direction", std::string("east")}, {"open_bit", false}}));
    set(at(-1), named("redstone_wire"));
    tick(90);
    CHECK(power(at(-1)) == 15);
    CHECK(use(at(1, 5), 91));
    tick(91);
    tick(93);
    CHECK(block(at(0), "unlit_redstone_torch"));
    CHECK(power(at(-1)) == 0);
    CHECK(use(at(1, 5), 94));
    tick(94);
    tick(96);
    CHECK(block(at(0), "redstone_torch"));
    CHECK(power(at(-1)) == 15);
    // Weighted and binary pressure plates, entity filtering and release hold.
    restart();
    set(at(0), named("stone_pressure_plate"));
    set(at(1), named("redstone_wire"));
    tick(100);
    circuits->PlateContact(at(0), false);
    tick(101);
    CHECK(power(at(0)) == 0);
    circuits->PlateContact(at(0), true);
    tick(102);
    CHECK(power(at(0)) == 15);
    CHECK(power(at(1)) == 15);
    tick(121);
    CHECK(power(at(0)) == 15);
    tick(122);
    CHECK(power(at(0)) == 0);
    CHECK(power(at(1)) == 0);
    set(at(0), named("heavy_weighted_pressure_plate"));
    tick(123);
    for (int i = 0; i < 11; ++i)
        circuits->PlateContact(at(0), false);
    tick(124);
    CHECK(power(at(0)) == 2);
    CHECK(power(at(1)) == 2);
    tick(134);
    CHECK(power(at(0)) == 0);
    // Comparator data-driven signal; side dust is an analog input, not a repeater.
    restart();
    analog.clear();
    set(at(0), named("chest"));
    analog[at(0)] = 1;
    set(at(1), state("unpowered_comparator", {{"minecraft:cardinal_direction", std::string("west")},
                                              {"output_lit_bit", false},
                                              {"output_subtract_bit", false}}));
    set(at(2), named("redstone_wire"));
    tick(200);
    tick(202);
    CHECK(power(at(2)) == 1);
    analog[at(0)] = 12;
    circuits->Notify(at(0));
    tick(203);
    tick(205);
    CHECK(power(at(2)) == 12);
    analog[at(0)] = 15;
    circuits->Notify(at(0));
    set(at(1, 6, 2), named("redstone_block"));
    set(at(1, 6, 1), named("redstone_wire"));
    tick(206);
    tick(208);
    CHECK(power(at(2)) == 15);
    CHECK(use(at(1), 209));
    tick(209);
    tick(211);
    CHECK(power(at(2)) == 0);
    // Same rear signal, but the side has a redstone block instead of dust.
    // The reference server does not treat the direct block as side input.
    set(at(1, 6, 1), named("redstone_block"));
    set(at(1, 6, 2), 0);
    tick(212);
    tick(214);
    CHECK(power(at(2)) == 15);
    // Observer faces west, pulses east and drives a bulb only on a rising edge.
    restart();
    analog.clear();
    set(at(7),
        state("observer", {{"minecraft:facing_direction", std::string("west")}, {"powered_bit", false}}));
    set(at(8), state("copper_bulb", {{"lit", false}, {"powered_bit", false}}));
    tick(300);
    CHECK(num(at(8), "lit") == 0);
    set(at(7, 6, 1), named("stone"));
    tick(301);
    tick(303);
    CHECK(num(at(8), "lit") == 0);
    set(at(6), named("stone"));
    tick(304);
    tick(306);
    CHECK(num(at(7), "powered_bit") == 1);
    CHECK(num(at(8), "lit") == 1);
    tick(308);
    CHECK(num(at(7), "powered_bit") == 0);
    CHECK(num(at(8), "powered_bit") == 0);
    CHECK(num(at(8), "lit") == 1);
    set(at(6), 0);
    tick(309);
    tick(311);
    tick(313);
    CHECK(num(at(8), "lit") == 0);
    // All six stable piston directions observed on BDS; normal pistons leave
    // pushed blocks in place and sticky pistons pull the supported block back.
    constexpr int dirs[6][3] = {{0, -1, 0}, {0, 1, 0}, {0, 0, 1}, {0, 0, -1}, {1, 0, 0}, {-1, 0, 0}};
    for (int dir = 0; dir < 6; ++dir) {
        restart();
        world.clear();
        const auto& d = dirs[dir];
        auto front = [&](int n) {
            return at(d[0] * n, 6 + d[1] * n, d[2] * n);
        };
        const auto source = dir < 4 ? at(1) : at(0, 7);
        set(at(0), state("piston", {{"facing_direction", int32_t(dir)}}));
        set(front(1), named("stone"));
        set(source, named("redstone_block"));
        tick(400);
        tick(402);
        CHECK(block(front(1), "piston_arm_collision"));
        CHECK(num(front(1), "facing_direction") == dir);
        CHECK(block(front(2), "stone"));
        set(source, 0);
        tick(404);
        tick(406);
        CHECK(world[front(1)] == 0);
        CHECK(block(front(2), "stone"));
    }
    restart();
    set(at(0), state("sticky_piston", {{"facing_direction", int32_t(4)}}));
    set(at(1), named("stone"));
    set(at(-1), named("redstone_block"));
    tick(420);
    tick(422);
    CHECK(block(at(1), "sticky_piston_arm_collision"));
    CHECK(block(at(2), "stone"));
    set(at(-1), 0);
    tick(423);
    tick(425);
    CHECK(block(at(1), "stone"));
    CHECK(world[at(2)] == 0);
    // No changes are committed on failed preflight (limit/unknown chunk/immovable block).
    restart();
    set(at(0), state("piston", {{"facing_direction", int32_t(4)}}));
    for (int x = 1; x <= 13; ++x)
        set(at(x), named("stone"));
    set(at(-1), named("redstone_block"));
    tick(440);
    tick(442);
    CHECK(block(at(1), "stone"));
    CHECK(world[at(14)] == 0);
    set(at(13), 0);
    unavailable = at(13);
    tick(444);
    tick(446);
    CHECK(block(at(1), "stone"));
    unavailable.reset();
    tick(448);
    tick(450);
    CHECK(block(at(1), "piston_arm_collision"));
    CHECK(block(at(13), "stone"));
    set(at(0), 0);
    tick(451);
    CHECK(world[at(1)] == 0);
    restart();
    set(at(0), state("sticky_piston", {{"facing_direction", int32_t(4)}}));
    set(at(1), named("chest"));
    set(at(-1), named("redstone_block"));
    tick(460);
    tick(462);
    CHECK(block(at(1), "chest"));
    CHECK(world[at(2)] == 0);
    // Front-only power is excluded, as observed in the BDS reference.
    restart();
    set(at(0), state("piston", {{"facing_direction", int32_t(4)}}));
    set(at(1), named("redstone_block"));
    tick(470);
    tick(472);
    CHECK(block(at(1), "redstone_block"));
    CHECK(world[at(2)] == 0);
    // BDS 1.26.65.1: power adjacent to the top half opens only the lower state;
    // trapdoors and gates follow power edges. Manual unpowered opening persists.
    restart();
    const auto bit = [&](uint16_t id, const std::string& key, bool value) {
        auto states = registry.States(id);
        bool found = false;
        for (auto& [k, v] : states)
            if (k == key) {
                v = value;
                found = true;
            }
        CHECK(found);
        const auto hash = BlockNetworkHash(registry.Name(id), states);
        CHECK(catalog.KnownHash(hash));
        return catalog.RegistryId(hash);
    };
    auto iron = bit(bit(named("iron_door"), "upper_block_bit", false), "open_bit", false);
    auto wood = bit(bit(named("wooden_door"), "upper_block_bit", false), "open_bit", false);
    set(at(0), iron);
    set(at(0, 7), bit(iron, "upper_block_bit", true));
    set(at(5), wood);
    set(at(5, 7), bit(wood, "upper_block_bit", true));
    set(at(10), bit(named("trapdoor"), "open_bit", false));
    set(at(15), bit(named("fence_gate"), "open_bit", false));
    tick(480);
    sounds = 0;
    set(at(1, 7), named("redstone_block"));
    set(at(6), named("redstone_block"));
    set(at(11), named("redstone_block"));
    set(at(16), named("redstone_block"));
    tick(481);
    CHECK(num(at(0), "open_bit") == 1);
    CHECK(num(at(0, 7), "open_bit") == 0);
    CHECK(num(at(5), "open_bit") == 1);
    CHECK(num(at(5, 7), "open_bit") == 0);
    CHECK(num(at(10), "open_bit") == 1);
    CHECK(num(at(15), "open_bit") == 1);
    CHECK(sounds == 4);
    set(at(1, 7), 0);
    set(at(6), 0);
    set(at(11), 0);
    set(at(16), 0);
    tick(482);
    CHECK(num(at(0), "open_bit") == 0);
    CHECK(num(at(5), "open_bit") == 0);
    CHECK(num(at(10), "open_bit") == 0);
    CHECK(num(at(15), "open_bit") == 0);
    CHECK(sounds == 8);
    set(at(10), bit(world[at(10)], "open_bit", true));
    tick(483);
    CHECK(num(at(10), "open_bit") == 1);
    CHECK(sounds == 8);
    set(at(20), named("tnt"));
    set(at(21), named("redstone_block"));
    tick(484);
    tick(485);
    CHECK(primed == 1);
    CHECK(world[at(20)] == 0);
    // Wind impacts use the same authoritative block-state transitions as manual controls.
    restart();
    set(at(0), wood);
    set(at(0, 7), bit(wood, "upper_block_bit", true));
    set(at(5), iron);
    set(at(5, 7), bit(iron, "upper_block_bit", true));
    CHECK(!blow(at(0, 7), 490));
    CHECK(blow(at(0), 490));
    CHECK(num(at(0), "open_bit") == 1);
    CHECK(blow(at(0), 491));
    CHECK(num(at(0), "open_bit") == 0);
    CHECK(!blow(at(5), 491));
    CHECK(num(at(5), "open_bit") == 0);
    set(at(1, 7), named("redstone_block"));
    CHECK(!blow(at(0), 492));
    set(at(10), bit(named("candle"), "lit", true));
    CHECK(blow(at(10), 492));
    CHECK(num(at(10), "lit") == 0);
    CHECK(!blow(at(10), 493));
    set(at(12), named("lever"));
    CHECK(blow(at(12), 494));
    CHECK(num(at(12), "open_bit") == 1);
    set(at(14), named("stone_button"));
    CHECK(blow(at(14), 495));
    CHECK(num(at(14), "button_pressed_bit") == 1);
    tick(515);
    CHECK(num(at(14), "button_pressed_bit") == 0);
    // PistonArm stable NBT follows the actual BDS block-entity record. Exercise
    // a head across a chunk boundary, rather than relying on local x/z wrapping.
    ChunkColumn col;
    auto base = state("sticky_piston", {{"facing_direction", int32_t(4)}});
    auto head = state("sticky_piston_arm_collision", {{"facing_direction", int32_t(4)}});
    col.Set(15, 80, 3, base);
    std::vector<uint8_t> bytes;
    nbt::Value root;
    col.AppendBlockActors(bytes, 0, 0);
    CHECK(nbt::Read(bytes, nbt::Encoding::Network, root));
    CHECK(root.String("id") == "PistonArm");
    CHECK(root.Int("State") == 0);
    CHECK(root.Int("isMovable") == 1);
    CHECK(root.Real("LastProgress") == 0);
    CHECK(root.Int("Sticky") == 1);
    bytes.clear();
    AppendBlockActorsWithLookup(col, bytes, 0, 0, 0, [&](int x, int y, int z) {
        return x == 16 && y == 80 && z == 3 ? head : uint16_t(0);
    });
    CHECK(nbt::Read(bytes, nbt::Encoding::Network, root));
    CHECK(root.Int("State") == 2);
    CHECK(root.Int("NewState") == 2);
    CHECK(root.Real("Progress") == 1);
    CHECK(root.Int("isMovable") == 0);
    CHECK(root.Int("x") == 15);
    std::printf("Redstone: %d failure(s)\n", failures);
    return failures ? 1 : 0;
}
