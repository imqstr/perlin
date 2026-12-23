#include "server/Redstone.hpp"
#include "world/level/block/BlockCatalog.hpp"
#include "world/level/block/Blocks.hpp"
#include "world/level/block/PistonArm.hpp"
#include "world/level/chunk/Chunk.hpp"
#include "util/Nbt.hpp"

#include <cstdio>
#include <map>
#include <string>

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

int main(int argc, char** argv) {
    const std::string data = argc > 1 ? argv[1] : "data";
    auto& catalog = BlockCatalog::Instance();
    auto& registry = BlockRegistry::Instance();
    std::string error;
    CHECK(catalog.Load(data, error));
    if (failures)
        return 1;
    Redstone r;
    using Pos = Redstone::Pos;
    std::map<Pos, uint16_t> world;
    std::map<Pos, int> analog;
    std::optional<Pos> unavailable;
    const auto at = [&](int x, int y = 6, int z = 0, int d = 0) {
        return Pos{d, x, y, z};
    };
    const auto named = [&](const std::string& n) {
        return catalog.DefaultBlock("minecraft:" + n);
    };
    Redstone::Access a{[&](Pos p) -> std::optional<uint16_t> {
                           if (unavailable && p == *unavailable)
                               return std::nullopt;
                           if (const auto it = world.find(p); it != world.end())
                               return it->second;
                           return uint16_t(0);
                       },
                       [&](uint16_t b) {
                           return registry.Name(b) == "minecraft:stone" ||
                                  registry.Name(b) == "minecraft:redstone_block";
                       },
                       [&](Pos p, uint16_t b) {
                           world[p] = b;
                       },
                       [&](Pos p) -> std::optional<int> {
                           auto it = analog.find(p);
                           if (it == analog.end())
                               return {};
                           return it->second;
                       }};
    const auto set = [&](Pos p, uint16_t id) {
        const auto old = world[p];
        world[p] = id;
        r.NotifyChanged(p, old, id, a);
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
    r.Tick(1, a);
    CHECK(power(at(1)) == 15);
    CHECK(power(at(2)) == 14);
    CHECK(block(at(3), "lit_redstone_lamp"));
    set(at(0), 0);
    r.Tick(2, a);
    CHECK(power(at(1)) == 0);
    CHECK(power(at(2)) == 0);
    r.Tick(6, a);
    CHECK(block(at(3), "redstone_lamp"));
    // Long loop and removal: stale mutually powered dust must decay to zero, not latch.
    set(at(0), named("redstone_block"));
    for (int x = 1; x <= 17; x++)
        set(at(x), named("redstone_wire"));
    r.Tick(10, a);
    for (int x = 1; x <= 17; x++)
        CHECK(power(at(x)) == std::max(0, 16 - x));
    for (int x = 1; x <= 5; x++)
        set(at(x, 6, 1), named("redstone_wire"));
    r.Tick(11, a);
    set(at(0), 0);
    r.Tick(12, a);
    for (int x = 1; x <= 17; x++)
        CHECK(power(at(x)) == 0);
    for (int x = 1; x <= 5; x++)
        CHECK(power(at(x, 6, 1)) == 0);
    // Lever and button interactions use actual protocol states, not invented hashes.
    set(at(0), named("lever"));
    r.Tick(20, a);
    CHECK(r.Use(at(0), 20, a));
    r.Tick(20, a);
    CHECK(num(at(0), "open_bit") == 1);
    CHECK(power(at(1)) == 15);
    CHECK(r.Use(at(0), 21, a));
    r.Tick(21, a);
    CHECK(power(at(1)) == 0);
    set(at(0), named("stone_button"));
    CHECK(r.Use(at(0), 30, a));
    r.Tick(30, a);
    CHECK(num(at(0), "button_pressed_bit") == 1);
    CHECK(power(at(1)) == 15);
    r.Tick(49, a);
    CHECK(num(at(0), "button_pressed_bit") == 1);
    r.Tick(50, a);
    CHECK(num(at(0), "button_pressed_bit") == 0);
    CHECK(power(at(1)) == 0);
    // No leakage between dimensions.
    set(at(0, 6, 0, 1), named("redstone_block"));
    r.Tick(51, a);
    CHECK(power(at(1)) == 0);
    // Climb a solid step, then remove the power across it.
    r.Clear();
    world.clear();
    set(at(0), named("redstone_block"));
    set(at(1), named("redstone_wire"));
    set(at(2), named("stone"));
    set(at(2, 7), named("redstone_wire"));
    r.Tick(60, a);
    CHECK(power(at(1)) == 15);
    CHECK(power(at(2, 7)) == 14);
    set(at(0), 0);
    r.Tick(61, a);
    CHECK(power(at(1)) == 0);
    CHECK(power(at(2, 7)) == 0);
    // BDS uses the cardinal direction for the repeater input. A west-facing state accepts power
    // from x-1 and sends power to x+1. Check the transition delay and direction.
    const auto state = [&](const std::string& name, StateList states) {
        const auto hash = BlockNetworkHash("minecraft:" + name, states);
        CHECK(catalog.KnownHash(hash));
        return catalog.RegistryId(hash);
    };
    r.Clear();
    world.clear();
    set(at(0), named("redstone_block"));
    set(at(1), state("unpowered_repeater", {{"locked", false},
                                            {"minecraft:cardinal_direction", std::string("west")},
                                            {"repeater_delay", int32_t(0)}}));
    set(at(2), named("redstone_wire"));
    set(at(1, 6, 1), named("redstone_wire"));
    r.Tick(70, a);
    CHECK(block(at(1), "unpowered_repeater"));
    r.Tick(71, a);
    CHECK(power(at(2)) == 0);
    r.Tick(72, a);
    CHECK(block(at(1), "powered_repeater"));
    CHECK(power(at(2)) == 15);
    CHECK(power(at(1, 6, 1)) == 0);
    set(at(0), 0);
    r.Tick(73, a);
    r.Tick(75, a);
    CHECK(block(at(1), "unpowered_repeater"));
    CHECK(power(at(2)) == 0);
    CHECK(r.Use(at(1), 76, a));
    CHECK(num(at(1), "repeater_delay") == 1);
    set(at(0), named("redstone_block"));
    r.Tick(77, a);
    r.Tick(80, a);
    CHECK(block(at(1), "unpowered_repeater"));
    r.Tick(81, a);
    CHECK(block(at(1), "powered_repeater"));
    // A lever attached to the solid block beneath the redstone torch switches its output off.
    r.Clear();
    world.clear();
    set(at(0, 5), named("stone"));
    set(at(0), state("redstone_torch", {{"torch_facing_direction", std::string("top")}}));
    set(at(1, 5), state("lever", {{"lever_direction", std::string("east")}, {"open_bit", false}}));
    set(at(-1), named("redstone_wire"));
    r.Tick(90, a);
    CHECK(power(at(-1)) == 15);
    CHECK(r.Use(at(1, 5), 91, a));
    r.Tick(91, a);
    r.Tick(93, a);
    CHECK(block(at(0), "unlit_redstone_torch"));
    CHECK(power(at(-1)) == 0);
    CHECK(r.Use(at(1, 5), 94, a));
    r.Tick(94, a);
    r.Tick(96, a);
    CHECK(block(at(0), "redstone_torch"));
    CHECK(power(at(-1)) == 15);
    // Weighted and binary pressure plates, entity filtering and release hold.
    r.Clear();
    world.clear();
    set(at(0), named("stone_pressure_plate"));
    set(at(1), named("redstone_wire"));
    r.Tick(100, a);
    r.PlateContact(at(0), false, a);
    r.Tick(101, a);
    CHECK(power(at(0)) == 0);
    r.PlateContact(at(0), true, a);
    r.Tick(102, a);
    CHECK(power(at(0)) == 15);
    CHECK(power(at(1)) == 15);
    r.Tick(121, a);
    CHECK(power(at(0)) == 15);
    r.Tick(122, a);
    CHECK(power(at(0)) == 0);
    CHECK(power(at(1)) == 0);
    set(at(0), named("heavy_weighted_pressure_plate"));
    r.Tick(123, a);
    for (int i = 0; i < 11; ++i)
        r.PlateContact(at(0), false, a);
    r.Tick(124, a);
    CHECK(power(at(0)) == 2);
    CHECK(power(at(1)) == 2);
    r.Tick(134, a);
    CHECK(power(at(0)) == 0);
    // Comparator data-driven signal; side dust is an analog input, not a repeater.
    r.Clear();
    world.clear();
    analog.clear();
    set(at(0), named("chest"));
    analog[at(0)] = 1;
    set(at(1), state("unpowered_comparator", {{"minecraft:cardinal_direction", std::string("west")},
                                              {"output_lit_bit", false},
                                              {"output_subtract_bit", false}}));
    set(at(2), named("redstone_wire"));
    r.Tick(200, a);
    r.Tick(202, a);
    CHECK(power(at(2)) == 1);
    analog[at(0)] = 12;
    r.Notify(at(0));
    r.Tick(203, a);
    r.Tick(205, a);
    CHECK(power(at(2)) == 12);
    analog[at(0)] = 15;
    r.Notify(at(0));
    set(at(1, 6, 2), named("redstone_block"));
    set(at(1, 6, 1), named("redstone_wire"));
    r.Tick(206, a);
    r.Tick(208, a);
    CHECK(power(at(2)) == 15);
    CHECK(r.Use(at(1), 209, a));
    r.Tick(209, a);
    r.Tick(211, a);
    CHECK(power(at(2)) == 0);
    // Same rear signal, but the side has a redstone block instead of dust.
    // The reference server does not treat the direct block as side input.
    set(at(1, 6, 1), named("redstone_block"));
    set(at(1, 6, 2), 0);
    r.Tick(212, a);
    r.Tick(214, a);
    CHECK(power(at(2)) == 15);
    // Observer faces west, pulses east and drives a bulb only on a rising edge.
    r.Clear();
    world.clear();
    analog.clear();
    set(at(7),
        state("observer", {{"minecraft:facing_direction", std::string("west")}, {"powered_bit", false}}));
    set(at(8), state("copper_bulb", {{"lit", false}, {"powered_bit", false}}));
    r.Tick(300, a);
    CHECK(num(at(8), "lit") == 0);
    set(at(7, 6, 1), named("stone"));
    r.Tick(301, a);
    r.Tick(303, a);
    CHECK(num(at(8), "lit") == 0);
    set(at(6), named("stone"));
    r.Tick(304, a);
    r.Tick(306, a);
    CHECK(num(at(7), "powered_bit") == 1);
    CHECK(num(at(8), "lit") == 1);
    r.Tick(308, a);
    CHECK(num(at(7), "powered_bit") == 0);
    CHECK(num(at(8), "powered_bit") == 0);
    CHECK(num(at(8), "lit") == 1);
    set(at(6), 0);
    r.Tick(309, a);
    r.Tick(311, a);
    r.Tick(313, a);
    CHECK(num(at(8), "lit") == 0);
    // All six stable piston directions observed on BDS; normal pistons leave
    // pushed blocks in place and sticky pistons pull the supported block back.
    constexpr int dirs[6][3] = {{0, -1, 0}, {0, 1, 0}, {0, 0, 1}, {0, 0, -1}, {1, 0, 0}, {-1, 0, 0}};
    for (int dir = 0; dir < 6; ++dir) {
        r.Clear();
        world.clear();
        const auto& d = dirs[dir];
        auto front = [&](int n) {
            return at(d[0] * n, 6 + d[1] * n, d[2] * n);
        };
        const auto source = dir < 4 ? at(1) : at(0, 7);
        set(at(0), state("piston", {{"facing_direction", int32_t(dir)}}));
        set(front(1), named("stone"));
        set(source, named("redstone_block"));
        r.Tick(400, a);
        r.Tick(402, a);
        CHECK(block(front(1), "piston_arm_collision"));
        CHECK(num(front(1), "facing_direction") == dir);
        CHECK(block(front(2), "stone"));
        set(source, 0);
        r.Tick(404, a);
        r.Tick(406, a);
        CHECK(world[front(1)] == 0);
        CHECK(block(front(2), "stone"));
    }
    r.Clear();
    world.clear();
    set(at(0), state("sticky_piston", {{"facing_direction", int32_t(4)}}));
    set(at(1), named("stone"));
    set(at(-1), named("redstone_block"));
    r.Tick(420, a);
    r.Tick(422, a);
    CHECK(block(at(1), "sticky_piston_arm_collision"));
    CHECK(block(at(2), "stone"));
    set(at(-1), 0);
    r.Tick(423, a);
    r.Tick(425, a);
    CHECK(block(at(1), "stone"));
    CHECK(world[at(2)] == 0);
    // No changes are committed on failed preflight (limit/unknown chunk/immovable block).
    r.Clear();
    world.clear();
    set(at(0), state("piston", {{"facing_direction", int32_t(4)}}));
    for (int x = 1; x <= 13; ++x)
        set(at(x), named("stone"));
    set(at(-1), named("redstone_block"));
    r.Tick(440, a);
    r.Tick(442, a);
    CHECK(block(at(1), "stone"));
    CHECK(world[at(14)] == 0);
    set(at(13), 0);
    unavailable = at(13);
    r.Tick(444, a);
    r.Tick(446, a);
    CHECK(block(at(1), "stone"));
    unavailable.reset();
    r.Tick(448, a);
    r.Tick(450, a);
    CHECK(block(at(1), "piston_arm_collision"));
    CHECK(block(at(13), "stone"));
    set(at(0), 0);
    r.Tick(451, a);
    CHECK(world[at(1)] == 0);
    r.Clear();
    world.clear();
    set(at(0), state("sticky_piston", {{"facing_direction", int32_t(4)}}));
    set(at(1), named("chest"));
    set(at(-1), named("redstone_block"));
    r.Tick(460, a);
    r.Tick(462, a);
    CHECK(block(at(1), "chest"));
    CHECK(world[at(2)] == 0);
    // Front-only power is excluded, as observed in the BDS reference.
    r.Clear();
    world.clear();
    set(at(0), state("piston", {{"facing_direction", int32_t(4)}}));
    set(at(1), named("redstone_block"));
    r.Tick(470, a);
    r.Tick(472, a);
    CHECK(block(at(1), "redstone_block"));
    CHECK(world[at(2)] == 0);
    // BDS 1.26.65.1: power adjacent to the top half opens only the lower state;
    // trapdoors and gates follow power edges. Manual unpowered opening persists.
    r.Clear();
    world.clear();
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
    r.Tick(480, a);
    int sounds = 0;
    a.openSound = [&](Pos, bool) {
        ++sounds;
    };
    set(at(1, 7), named("redstone_block"));
    set(at(6), named("redstone_block"));
    set(at(11), named("redstone_block"));
    set(at(16), named("redstone_block"));
    r.Tick(481, a);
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
    r.Tick(482, a);
    CHECK(num(at(0), "open_bit") == 0);
    CHECK(num(at(5), "open_bit") == 0);
    CHECK(num(at(10), "open_bit") == 0);
    CHECK(num(at(15), "open_bit") == 0);
    CHECK(sounds == 8);
    set(at(10), bit(world[at(10)], "open_bit", true));
    r.Tick(483, a);
    CHECK(num(at(10), "open_bit") == 1);
    CHECK(sounds == 8);
    int primed = 0;
    a.primeTnt = [&](Pos p) {
        CHECK(p == at(20));
        ++primed;
        return true;
    };
    set(at(20), named("tnt"));
    set(at(21), named("redstone_block"));
    r.Tick(484, a);
    r.Tick(485, a);
    CHECK(primed == 1);
    CHECK(world[at(20)] == 0);
    // Wind impacts use the same authoritative block-state transitions as manual controls.
    r.Clear();
    world.clear();
    set(at(0), wood);
    set(at(0, 7), bit(wood, "upper_block_bit", true));
    set(at(5), iron);
    set(at(5, 7), bit(iron, "upper_block_bit", true));
    CHECK(!r.WindUse(at(0, 7), 490, a));
    CHECK(r.WindUse(at(0), 490, a));
    CHECK(num(at(0), "open_bit") == 1);
    CHECK(r.WindUse(at(0), 491, a));
    CHECK(num(at(0), "open_bit") == 0);
    CHECK(!r.WindUse(at(5), 491, a));
    CHECK(num(at(5), "open_bit") == 0);
    set(at(1, 7), named("redstone_block"));
    CHECK(!r.WindUse(at(0), 492, a));
    set(at(10), bit(named("candle"), "lit", true));
    CHECK(r.WindUse(at(10), 492, a));
    CHECK(num(at(10), "lit") == 0);
    CHECK(!r.WindUse(at(10), 493, a));
    set(at(12), named("lever"));
    CHECK(r.WindUse(at(12), 494, a));
    CHECK(num(at(12), "open_bit") == 1);
    set(at(14), named("stone_button"));
    CHECK(r.WindUse(at(14), 495, a));
    CHECK(num(at(14), "button_pressed_bit") == 1);
    r.Tick(515, a);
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
