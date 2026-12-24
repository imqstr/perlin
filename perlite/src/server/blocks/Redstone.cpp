#include "server/blocks/Redstone.hpp"
#include "server/level/WorldClock.hpp"
#include "world/container/ContainerKind.hpp"
#include "world/actor/ActorManager.hpp"
#include "world/level/block/BlockCatalog.hpp"
#include "world/level/block/Blocks.hpp"
#include "world/level/levelgen/bedrock/BlockTraits.hpp"

#include <algorithm>
#include <cmath>
#include <ranges>
#include <string_view>

namespace perlin::server {
    namespace {
        constexpr int kMaxUpdates = 32768;
        constexpr std::array<std::array<int, 3>, 6> kSides{
            {{0, 0, -1}, {0, 0, 1}, {-1, 0, 0}, {1, 0, 0}, {0, -1, 0}, {0, 1, 0}}};
        constexpr const char* kWireState[4] = {"redstone_north", "redstone_south", "redstone_west",
                                               "redstone_east"};
        int Number(const StateList& states, std::string_view name, int fallback = 0) {
            for (const auto& [k, v] : states)
                if (k == name) {
                    if (const auto* n = std::get_if<int32_t>(&v))
                        return *n;
                    if (const auto* b = std::get_if<bool>(&v))
                        return *b ? 1 : 0;
                }
            return fallback;
        }
        bool SameName(uint16_t a, uint16_t b) {
            return bedrock::Blocks::Get().SameKind(a, b);
        }
        std::string Text(const StateList& states, std::string_view name) {
            for (const auto& [k, v] : states)
                if (k == name)
                    if (const auto* s = std::get_if<std::string>(&v))
                        return *s;
            return {};
        }
        uint16_t With(uint16_t id, const std::string& name, StateList states) {
            // Do not register synthetic states that the current Bedrock block table doesn't contain.
            const auto hash = BlockNetworkHash(name, states);
            const auto& catalog = BlockCatalog::Instance();
            return catalog.KnownHash(hash) ? catalog.RegistryId(hash) : id;
        }
        uint16_t SetState(uint16_t id, std::string_view key, StateValue value) {
            auto& registry = BlockRegistry::Instance();
            auto states = registry.States(id);
            for (auto& [k, v] : states)
                if (k == key) {
                    if (v == value)
                        return id;
                    v = std::move(value);
                    return With(id, registry.Name(id), std::move(states));
                }
            return id;
        }
        std::array<int, 3> Direction(std::string_view dir) {
            if (dir == "north")
                return {0, 0, -1};
            if (dir == "south")
                return {0, 0, 1};
            if (dir == "west")
                return {-1, 0, 0};
            if (dir == "east")
                return {1, 0, 0};
            if (dir == "up")
                return {0, 1, 0};
            if (dir == "down")
                return {0, -1, 0};
            return {0, 0, 0};
        }
        // Only ordinary full blocks. Slime and honey, fragile blocks and block actors are left alone.
        bool Pushable(std::string_view name) {
            if (!name.starts_with("minecraft:"))
                return false;
            const std::string_view n = name.substr(10);
            static constexpr std::string_view kNames[] = {"stone",
                                                          "cobblestone",
                                                          "dirt",
                                                          "grass_block",
                                                          "sand",
                                                          "red_sand",
                                                          "gravel",
                                                          "andesite",
                                                          "diorite",
                                                          "granite",
                                                          "deepslate",
                                                          "cobbled_deepslate",
                                                          "netherrack",
                                                          "end_stone",
                                                          "calcite",
                                                          "tuff",
                                                          "mud",
                                                          "packed_mud",
                                                          "clay",
                                                          "glass",
                                                          "brick_block",
                                                          "sandstone",
                                                          "red_sandstone",
                                                          "bookshelf",
                                                          "quartz_block",
                                                          "redstone_block",
                                                          "coal_block",
                                                          "iron_block",
                                                          "gold_block",
                                                          "diamond_block",
                                                          "emerald_block",
                                                          "lapis_block",
                                                          "netherite_block",
                                                          "copper_block",
                                                          "wool",
                                                          "terracotta",
                                                          "concrete",
                                                          "concrete_powder"};
            static constexpr std::string_view kEndings[] = {"_planks", "_log",           "_wood",
                                                            "_stem",   "_hyphae",        "_terracotta",
                                                            "_wool",   "_concrete",      "_concrete_powder",
                                                            "_ore",    "_stained_glass", "_bricks"};
            return std::ranges::find(kNames, n) != std::end(kNames) ||
                   std::ranges::any_of(kEndings, [&](std::string_view ending) {
                       return n.ends_with(ending);
                   });
        }
        uint16_t Lamp(uint16_t id, bool on) {
            return With(id, on ? "minecraft:lit_redstone_lamp" : "minecraft:redstone_lamp", {});
        }
    }

    Redstone::Redstone(BlockWorld& blocks, const WorldClock& clock, Outside outside)
        : blocks(blocks), clock(clock), outside(std::move(outside)) {}

    const Redstone::Info& Redstone::Describe(uint16_t id) {
        if (const auto found = info.find(id); found != info.end())
            return found->second;
        Info r;
        const auto& reg = BlockRegistry::Instance();
        const std::string name = reg.Name(id);
        if (name == "minecraft:redstone_wire") {
            r.kind = Kind::Wire;
            r.power = std::clamp(Number(reg.States(id), "redstone_signal"), 0, 15);
        } else if (name == "minecraft:redstone_block") {
            r.kind = Kind::Block;
            r.power = 15;
        } else if (name == "minecraft:lever") {
            r.kind = Kind::Lever;
            const auto states = reg.States(id);
            r.on = Number(states, "open_bit") != 0;
            r.power = r.on ? 15 : 0;
            const auto dir = Text(states, "lever_direction");
            if (dir.starts_with("up_"))
                r.support = {0, -1, 0};
            else if (dir.starts_with("down_"))
                r.support = {0, 1, 0};
            else if (dir == "north")
                r.support = {0, 0, 1};
            else if (dir == "south")
                r.support = {0, 0, -1};
            else if (dir == "west")
                r.support = {1, 0, 0};
            else if (dir == "east")
                r.support = {-1, 0, 0};
        } else if (name.ends_with("_button")) {
            r.kind = Kind::Button;
            const auto states = reg.States(id);
            r.on = Number(states, "button_pressed_bit") != 0;
            r.power = r.on ? 15 : 0;
            r.duration = (name == "minecraft:stone_button" || name == "minecraft:polished_blackstone_button")
                             ? 20
                             : 30;
            constexpr int kSupport[6][3] = {{0, 1, 0},  {0, -1, 0}, {0, 0, 1},
                                            {0, 0, -1}, {1, 0, 0},  {-1, 0, 0}};
            const int facing = std::clamp(Number(states, "facing_direction", 1), 0, 5);
            std::copy_n(kSupport[facing], 3, r.support.begin());
        } else if (name == "minecraft:redstone_lamp" || name == "minecraft:lit_redstone_lamp") {
            r.kind = Kind::Lamp;
            r.on = name == "minecraft:lit_redstone_lamp";
        } else if (name == "minecraft:powered_repeater" || name == "minecraft:unpowered_repeater") {
            r.kind = Kind::Repeater;
            r.on = name == "minecraft:powered_repeater";
            r.power = r.on ? 15 : 0;
            const auto states = reg.States(id);
            r.duration = 2 * (std::clamp(Number(states, "repeater_delay"), 0, 3) + 1);
            // The Bedrock cardinal direction identifies the input/back, not the output.
            const auto dir = Text(states, "minecraft:cardinal_direction");
            if (dir == "north")
                r.support = {0, 0, -1};
            else if (dir == "south")
                r.support = {0, 0, 1};
            else if (dir == "west")
                r.support = {-1, 0, 0};
            else
                r.support = {1, 0, 0};
        } else if (name == "minecraft:powered_comparator" || name == "minecraft:unpowered_comparator") {
            r.kind = Kind::Comparator;
            const auto states = reg.States(id);
            r.on = name == "minecraft:powered_comparator";
            r.subtract = Number(states, "output_subtract_bit") != 0;
            r.support = Direction(Text(states, "minecraft:cardinal_direction"));
            r.duration = 2;
        } else if (name == "minecraft:observer") {
            r.kind = Kind::Observer;
            haveObserver = true;
            const auto states = reg.States(id);
            r.on = Number(states, "powered_bit") != 0;
            r.power = r.on ? 15 : 0;
            r.support = Direction(Text(states, "minecraft:facing_direction"));
            r.duration = 2;
        } else if (name == "minecraft:piston" || name == "minecraft:sticky_piston" ||
                   name == "minecraft:piston_arm_collision" ||
                   name == "minecraft:sticky_piston_arm_collision") {
            r.kind = name.ends_with("arm_collision") ? Kind::PistonHead : Kind::Piston;
            r.sticky = name.starts_with("minecraft:sticky_");
            // Bedrock piston facing_direction is reversed horizontally relative to
            // most other legacy facing states. All six confirmed on BDS 1.26.65.1.
            constexpr int directions[6][3] = {{0, -1, 0}, {0, 1, 0}, {0, 0, 1},
                                              {0, 0, -1}, {1, 0, 0}, {-1, 0, 0}};
            std::copy_n(directions[std::clamp(Number(reg.States(id), "facing_direction"), 0, 5)], 3,
                        r.support.begin());
        } else if (name.ends_with("copper_bulb")) {
            r.kind = Kind::Bulb;
            r.on = Number(reg.States(id), "powered_bit") != 0;
        } else if (name == "minecraft:redstone_torch" || name == "minecraft:unlit_redstone_torch") {
            r.kind = Kind::Torch;
            r.on = name == "minecraft:redstone_torch";
            r.power = r.on ? 15 : 0;
            r.duration = 2;
            const auto dir = Text(reg.States(id), "torch_facing_direction");
            if (dir == "north")
                r.support = {0, 0, -1};
            else if (dir == "south")
                r.support = {0, 0, 1};
            else if (dir == "west")
                r.support = {-1, 0, 0};
            else if (dir == "east")
                r.support = {1, 0, 0};
            else
                r.support = {0, -1, 0};
        } else if (name == "minecraft:hopper" || name == "minecraft:dropper" ||
                   name == "minecraft:dispenser" || name == "minecraft:crafter") {
            r.kind = Kind::Automation;
        } else if (name.ends_with("_door") || name.ends_with("trapdoor") || name.ends_with("fence_gate")) {
            r.kind = Kind::Openable;
            r.door = name.ends_with("_door");
            const auto states = reg.States(id);
            r.upper = r.door && Number(states, "upper_block_bit") != 0;
            r.on = Number(states, "open_bit") != 0;
        } else if (name == "minecraft:tnt") {
            r.kind = Kind::Tnt;
        } else if (name.ends_with("_pressure_plate")) {
            r.kind = Kind::Plate;
            havePlate = true;
            r.power = std::clamp(Number(reg.States(id), "redstone_signal"), 0, 15);
            r.plateDivisor = name == "minecraft:light_weighted_pressure_plate"   ? 1
                             : name == "minecraft:heavy_weighted_pressure_plate" ? 10
                                                                                 : 0;
            r.livingOnly = name == "minecraft:stone_pressure_plate" ||
                           name == "minecraft:polished_blackstone_pressure_plate";
            r.duration = r.plateDivisor ? 10 : r.livingOnly ? 20 : 30;
        } else if (name == "minecraft:trapped_chest") {
            r.kind = Kind::TrappedChest;
        } else if (name == "minecraft:daylight_detector" || name == "minecraft:daylight_detector_inverted") {
            r.kind = Kind::OtherSource;
            r.power = std::clamp(Number(reg.States(id), "redstone_signal"), 0, 15);
        }
        r.iron = name == "minecraft:iron_door" || name == "minecraft:iron_trapdoor";
        r.candle = name.ends_with("candle") || name.ends_with("candle_cake");
        r.bell = name == "minecraft:bell";
        r.pushable = Pushable(name);
        r.fragile = container::ShulkerName(name);
        haveCircuit |= r.kind != Kind::Other;
        return info.emplace(id, r).first->second;
    }
    bool Redstone::Relevant(uint16_t id) {
        return id != BlockRegistry::kAir && Describe(id).kind != Kind::Other;
    }
    std::vector<BlockPos> Redstone::WakeChunk(int dimension, ChunkPos pos, const ChunkColumn& column) {
        std::vector<BlockPos> machines;
        const auto range = RangeOf(dimension);
        for (int s = range.FirstSection(); s < range.FirstSection() + range.SectionCount(); ++s) {
            const ChunkSection& section = column.SectionAt(s);
            if (!section.MayContain([this](uint16_t id) {
                    return Relevant(id);
                }))
                continue;
            for (int x = 0; x < 16; ++x)
                for (int z = 0; z < 16; ++z)
                    for (int y = 0; y < 16; ++y) {
                        const uint16_t id = section.Block(CellIndex(x, y, z));
                        if (!Relevant(id))
                            continue;
                        const BlockPos at{dimension, pos.x * 16 + x, kMinY + s * 16 + y, pos.z * 16 + z};
                        Notify(at);
                        if (Describe(id).kind == Kind::Automation)
                            machines.push_back(at);
                    }
        }
        return machines;
    }
    void Redstone::Enqueue(const BlockPos& p) {
        if (pending.insert(p).second)
            queue.push_back(p);
    }
    void Redstone::Notify(const BlockPos& p) {
        // Include stepped wires and the blocks on the far side of a strongly powered conductor.
        Enqueue(p);
        for (const auto& side : kSides) {
            const BlockPos q = p.Offset(side);
            Enqueue(q);
            for (const auto& second : kSides)
                Enqueue(q.Offset(second));
        }
    }
    void Redstone::OnBlockChanged(const BlockChange& change) {
        const auto& [p, old, next, placed] = change;
        if (old == next)
            return;
        if (!old && !next)
            return;
        const Info &before = Describe(old), &after = Describe(next);
        if (before.kind == Kind::Openable &&
            (after.kind != Kind::Openable || before.upper != after.upper || !SameName(old, next))) {
            poweredOpenables.erase(before.upper ? p.Offset(0, -1, 0) : p);
        }
        if (before.kind == Kind::Comparator && after.kind != Kind::Comparator)
            comparatorOutput.erase(p);
        if (before.kind == Kind::Piston && (after.kind != Kind::Piston || before.support != after.support ||
                                            before.sticky != after.sticky)) {
            blockedPistons.erase(p);
            timers.erase(p);
        }
        if (before.kind == Kind::Observer &&
            (after.kind != Kind::Observer || before.support != after.support)) {
            observerChanges.erase(p);
            timers.erase(p);
        }
        // A front-block mutation triggers an observer; unrelated neighbor updates do not.
        if (haveObserver)
            for (const auto& side : kSides) {
                const BlockPos q = p.Offset(side);
                const auto id = blocks.Read(q);
                if (!id)
                    continue;
                const Info& i = Describe(*id);
                if (i.kind == Kind::Observer && q.Offset(i.support) == p) {
                    observerChanges.insert(q);
                    Enqueue(q);
                }
            }
        if (before.kind != Kind::Other || after.kind != Kind::Other) {
            Notify(p);
            return;
        }
        if (!haveCircuit)
            return;
        // Large edits of ordinary blocks must not flood the circuit queue. Only a circuit
        // within two blocks can be affected by a support or conductor changing here.
        const auto check = [&](BlockPos q) {
            if (pending.contains(q))
                return;
            const auto id = blocks.Read(q);
            if (id && Relevant(*id))
                Enqueue(q);
        };
        for (const auto& side : kSides) {
            const BlockPos q = p.Offset(side);
            check(q);
            for (const auto& second : kSides)
                check(q.Offset(second));
        }
    }
    void Redstone::Change(const BlockPos& p, uint16_t old, uint16_t id) {
        if (old != id)
            blocks.Write(p, id);
    }
    int Redstone::DirectPower(const BlockPos& source, const BlockPos& target, bool strongOnly) {
        const auto id = blocks.Read(source);
        return id ? PowerOf(Describe(*id), source, target, strongOnly) : 0;
    }
    int Redstone::PowerOf(const Info& i, const BlockPos& source, const BlockPos& target,
                          bool strongOnly) const {
        switch (i.kind) {
        case Kind::Block:
            return strongOnly ? 0 : 15;
        case Kind::Lever:
        case Kind::Button:
            return !strongOnly || source.Offset(i.support) == target ? i.power : 0;
        case Kind::Repeater:
        case Kind::Observer:
        case Kind::Comparator:
            return source.Offset(i.support, -1) == target
                       ? (i.kind == Kind::Comparator ? ComparatorLevel(source) : i.power)
                       : 0;
        case Kind::Torch:
            if (source.Offset(i.support) == target)
                return 0;
            return !strongOnly || source.Offset(0, 1, 0) == target ? i.power : 0;
        case Kind::TrappedChest:
            return (!strongOnly || source.Offset(0, -1, 0) == target)
                       ? std::clamp(outside.chestViewers(source), 0, 15)
                       : 0;
        case Kind::Plate:
        case Kind::OtherSource:
            return !strongOnly || source.Offset(0, -1, 0) == target ? i.power : 0;
        default:
            return 0;
        }
    }
    int Redstone::WirePower(const BlockPos& source, const BlockPos& target) {
        const auto id = blocks.Read(source);
        return id ? PowerOfWire(*id, Describe(*id), source, target) : 0;
    }
    int Redstone::PowerOfWire(uint16_t id, const Info& i, const BlockPos& source, const BlockPos& target) {
        if (i.kind != Kind::Wire)
            return 0;
        if (source.y == target.y + 1 && source.x == target.x && source.z == target.z)
            return i.power;
        if (source.y != target.y)
            return 0;
        const auto states = BlockRegistry::Instance().States(id);
        for (int k = 0; k < 4; ++k)
            if (source.Offset(kSides[k]) == target && Text(states, kWireState[k]) != "none")
                return i.power;
        return 0;
    }
    int Redstone::Input(const BlockPos& p, bool wire) {
        int power = 0;
        for (const auto& side : kSides) {
            const BlockPos q = p.Offset(side);
            const auto id = blocks.Read(q);
            if (!id)
                continue;
            const Info& i = Describe(*id);
            power = std::max(power, PowerOf(i, q, p, false));
            if (!wire)
                power = std::max(power, PowerOfWire(*id, i, q, p));
            if (outside.conducts(*id))
                for (const auto& second : kSides)
                    power = std::max(power, DirectPower(q.Offset(second), q, true));
        }
        return power;
    }
    int Redstone::RepeaterInput(const BlockPos& p, const Info& i) {
        const BlockPos q = p.Offset(i.support);
        int power = std::max(DirectPower(q, p, false), WirePower(q, p));
        if (const auto id = blocks.Read(q); id && outside.conducts(*id))
            for (const auto& side : kSides) {
                const BlockPos from = q.Offset(side);
                power = std::max(power, DirectPower(from, q, true));
                power = std::max(power, WirePower(from, q));
            }
        return power;
    }
    int Redstone::ComparatorLevel(const BlockPos& p) const {
        const auto it = comparatorOutput.find(p);
        return it == comparatorOutput.end() ? 0 : it->second;
    }
    int Redstone::ComparatorInput(const BlockPos& p, const Info& i) {
        const BlockPos back = p.Offset(i.support);
        int rear = RepeaterInput(p, i);
        if (auto level = outside.analog(back)) {
            rear = *level;
        } else if (rear < 15) {
            if (auto id = blocks.Read(back); id && outside.conducts(*id))
                if (auto level = outside.analog(back.Offset(i.support)))
                    rear = *level;
        }
        int sidePower = 0;
        for (int sign : {-1, 1}) {
            const BlockPos q = p.Offset(sign * i.support[2], 0, sign * i.support[0]);
            const auto id = blocks.Read(q);
            if (!id)
                continue;
            const auto n = Describe(*id);
            if (n.kind == Kind::Wire)
                sidePower = std::max(sidePower, n.power);
            // BDS 1.26.65.1 ignores a directly adjacent redstone block on the
            // comparator side, while a side wire powered by that block counts.
            else if (n.kind == Kind::Repeater || n.kind == Kind::Comparator || n.kind == Kind::Observer)
                sidePower = std::max(sidePower, DirectPower(q, p, false));
        }
        rear = std::clamp(rear, 0, 15);
        return i.subtract ? std::max(0, rear - sidePower) : rear >= sidePower ? rear : 0;
    }
    bool Redstone::RepeaterLocked(const BlockPos& p, const Info& i) {
        for (int sign : {-1, 1}) {
            const BlockPos q = p.Offset(sign * i.support[2], 0, sign * i.support[0]);
            const auto id = blocks.Read(q);
            if (id && Describe(*id).kind == Kind::Repeater && DirectPower(q, p, false) > 0)
                return true;
        }
        return false;
    }
    bool Redstone::TorchPowered(const BlockPos& p, const Info& i) {
        const BlockPos support = p.Offset(i.support);
        for (const auto& side : kSides) {
            const BlockPos q = support.Offset(side);
            if (q == p)
                continue;
            if (DirectPower(q, support, true) > 0 || WirePower(q, support) > 0)
                return true;
        }
        return false;
    }
    bool Redstone::PistonPowered(const BlockPos& p, const Info& i) {
        const auto front = p.Offset(i.support);
        for (const auto& side : kSides) {
            const auto q = p.Offset(side);
            if (q == front)
                continue;
            if (DirectPower(q, p, false) > 0 || WirePower(q, p) > 0)
                return true;
            const auto id = blocks.Read(q);
            if (id && outside.conducts(*id))
                for (const auto& second : kSides)
                    if (DirectPower(q.Offset(second), q, true) > 0)
                        return true;
        }
        return false;
    }
    bool Redstone::PistonExtended(const BlockPos& p, const Info& i) {
        const auto id = blocks.Read(p.Offset(i.support));
        if (!id)
            return false;
        const auto head = Describe(*id);
        return head.kind == Kind::PistonHead && head.support == i.support && head.sticky == i.sticky;
    }
    bool Redstone::PistonMovable(const BlockPos& p, uint16_t id) {
        return id && outside.conducts(id) && outside.movable(p, id) && Describe(id).pushable;
    }
    bool Redstone::PistonMove(const BlockPos& p, const Info& i, bool extend) {
        const auto at = [&](int n) {
            return p.Offset(i.support, n);
        };
        const auto front = blocks.Read(at(1));
        if (!front)
            return false;
        if (extend) {
            const auto base = blocks.Read(p);
            if (!base)
                return false;
            const int facing = Number(BlockRegistry::Instance().States(*base), "facing_direction");
            const auto hash = BlockNetworkHash(i.sticky ? "minecraft:sticky_piston_arm_collision"
                                                        : "minecraft:piston_arm_collision",
                                               {{"facing_direction", int32_t(facing)}});
            const auto& catalog = BlockCatalog::Instance();
            if (!catalog.KnownHash(hash))
                return false;
            const auto head = catalog.RegistryId(hash);
            std::array<uint16_t, 14> chain{};
            int end = 1;
            // Fully preflight the chain before changing a single cell. At most 12
            // blocks; the 13th position must be empty and loaded.
            for (; end <= 13; ++end) {
                const auto id = blocks.Read(at(end));
                if (!id)
                    return false;
                chain[end] = *id;
                if (!*id || Describe(*id).fragile)
                    break;
                if (end == 13 || !PistonMovable(at(end), *id))
                    return false;
            }
            if (chain[end])
                outside.drop(at(end), chain[end]);
            for (int n = end; n >= 2; --n)
                Change(at(n), chain[n], chain[n - 1]);
            Change(at(1), chain[1], head);
        } else {
            // A sticky piston only pulls the directly adjacent supported full block.
            const auto pull = blocks.Read(at(2));
            if (i.sticky && pull && PistonMovable(at(2), *pull)) {
                Change(at(1), *front, *pull);
                Change(at(2), *pull, 0);
            } else
                Change(at(1), *front, 0);
        }
        return true;
    }
    void Redstone::Update(const BlockPos& p, uint64_t tick) {
        const auto id = blocks.Read(p);
        if (!id) {
            timers.erase(p);
            comparatorOutput.erase(p);
            observerChanges.erase(p);
            blockedPistons.erase(p);
            poweredOpenables.erase(p);
            return;
        }
        const Info i = Describe(*id);
        if (i.kind == Kind::Openable) {
            // The lower half is authoritative in Bedrock. Either half accepts power.
            if (i.door && i.upper) {
                const auto lower = p.Offset(0, -1, 0);
                const auto b = blocks.Read(lower);
                if (b && !Describe(*b).upper && SameName(*b, *id))
                    Enqueue(lower);
                return;
            }
            bool powered = Input(p, false) > 0;
            if (i.door) {
                const auto upper = p.Offset(0, 1, 0);
                const auto b = blocks.Read(upper);
                if (!b || !Describe(*b).upper || !SameName(*b, *id)) {
                    poweredOpenables.erase(p);
                    return;
                }
                powered = powered || Input(upper, false) > 0;
            }
            const bool was = poweredOpenables.contains(p);
            if (powered)
                poweredOpenables.insert(p);
            else
                poweredOpenables.erase(p);
            // React to power transitions, not unrelated updates to manually opened blocks.
            if (powered != was && powered != i.on) {
                const auto next = SetState(*id, "open_bit", powered);
                Change(p, *id, next);
                if (next != *id)
                    outside.opened(p, powered);
            }
            return;
        }
        if (i.kind == Kind::Tnt) {
            if (Input(p, false) > 0 && outside.primeTnt(p))
                Change(p, *id, 0);
            return;
        }
        if (i.kind == Kind::PistonHead) {
            const auto base = blocks.Read(p.Offset(i.support, -1));
            if (base) {
                const auto b = Describe(*base);
                if (b.kind != Kind::Piston || b.support != i.support || b.sticky != i.sticky)
                    Change(p, *id, 0);
            }
            return;
        }
        if (i.kind == Kind::Piston) {
            const bool want = PistonPowered(p, i), extended = PistonExtended(p, i);
            if (want != extended) {
                if (!timers.contains(p) || timers[p].expected != *id)
                    timers[p] = {tick + 2, TimerKind::PistonSwitch, *id};
            } else {
                timers.erase(p);
                blockedPistons.erase(p);
            }
            return;
        }
        if (i.kind == Kind::Observer) {
            const bool changed = observerChanges.erase(p) > 0;
            if (i.on) {
                if (!timers.contains(p))
                    timers[p] = {tick + 2, TimerKind::ObserverOff, *id};
            } else if (changed && !timers.contains(p))
                timers[p] = {tick + 2, TimerKind::ObserverOn, *id};
            return;
        }
        if (i.kind == Kind::Comparator) {
            const int desired = ComparatorInput(p, i);
            if (desired != ComparatorLevel(p) || (desired > 0) != i.on) {
                if (!timers.contains(p) || timers[p].expected != *id)
                    timers[p] = {tick + 2, TimerKind::ComparatorSwitch, *id};
            } else
                timers.erase(p);
            return;
        }
        if (i.kind == Kind::Bulb) {
            const bool powered = Input(p, false) > 0;
            if (powered != i.on) {
                auto next = SetState(*id, "powered_bit", powered);
                if (powered)
                    next = SetState(next, "lit", Number(BlockRegistry::Instance().States(*id), "lit") == 0);
                Change(p, *id, next);
            }
            return;
        }
        if (i.kind == Kind::Plate) {
            if (i.power > 0 && !activePlates.contains(p))
                activePlates[p] = tick + static_cast<uint64_t>(i.duration);
            return;
        }
        if (i.kind == Kind::Wire) {
            auto states = BlockRegistry::Instance().States(*id);
            int power = Input(p, true);
            const auto above = blocks.Read(p.Offset(0, 1, 0));
            const bool canClimb = above && !outside.conducts(*above);
            std::array<std::string, 4> connections{"none", "none", "none", "none"};
            for (int k = 0; k < 4; k++) {
                const BlockPos q = p.Offset(kSides[k]);
                const auto neighbor = blocks.Read(q);
                if (!neighbor)
                    continue;
                const Info n = Describe(*neighbor);
                if (n.kind == Kind::Wire) {
                    connections[k] = "side";
                    power = std::max(power, n.power - 1);
                } else if ((n.kind == Kind::Repeater || n.kind == Kind::Comparator ||
                            n.kind == Kind::Observer) &&
                           (q.Offset(n.support) == p || q.Offset(n.support, -1) == p)) {
                    connections[k] = "side";
                } else if (n.kind == Kind::Block || n.kind == Kind::Lever || n.kind == Kind::Button ||
                           n.kind == Kind::Torch || n.kind == Kind::Plate || n.kind == Kind::OtherSource ||
                           n.kind == Kind::Automation || n.kind == Kind::TrappedChest) {
                    connections[k] = "side";
                } else if (outside.conducts(*neighbor) && canClimb) {
                    const auto upper = blocks.Read(q.Offset(0, 1, 0));
                    if (upper && Describe(*upper).kind == Kind::Wire) {
                        connections[k] = "up";
                        power = std::max(power, Describe(*upper).power - 1);
                    }
                } else if (!outside.conducts(*neighbor)) {
                    const auto lower = blocks.Read(q.Offset(0, -1, 0));
                    if (lower && Describe(*lower).kind == Kind::Wire) {
                        connections[k] = "side";
                        power = std::max(power, Describe(*lower).power - 1);
                    }
                }
            }
            // Auto-connect a single arm into a line, or an isolated piece into a cross.
            const bool ns = connections[0] != "none" || connections[1] != "none";
            const bool ew = connections[2] != "none" || connections[3] != "none";
            if (!ns)
                for (int k : {2, 3})
                    if (connections[k] == "none")
                        connections[k] = "side";
            if (!ew)
                for (int k : {0, 1})
                    if (connections[k] == "none")
                        connections[k] = "side";
            for (auto& [key, value] : states) {
                if (key == "redstone_signal")
                    value = static_cast<int32_t>(std::clamp(power, 0, 15));
                for (int k = 0; k < 4; k++)
                    if (key == kWireState[k])
                        value = connections[k];
            }
            Change(p, *id, With(*id, "minecraft:redstone_wire", std::move(states)));
        } else if (i.kind == Kind::Repeater || i.kind == Kind::Torch) {
            const bool desired = i.kind == Kind::Repeater ? RepeaterInput(p, i) > 0 : !TorchPowered(p, i);
            const auto kind = i.kind == Kind::Repeater ? TimerKind::RepeaterSwitch : TimerKind::TorchSwitch;
            if (i.kind == Kind::Repeater && RepeaterLocked(p, i)) {
                timers.erase(p);
                return;
            }
            if (desired != i.on) {
                const auto it = timers.find(p);
                if (it == timers.end() || it->second.kind != kind || it->second.expected != *id)
                    timers[p] = {tick + static_cast<uint64_t>(i.duration), kind, *id};
            } else
                timers.erase(p);
        } else if (i.kind == Kind::Lamp) {
            if (Input(p, false) > 0) {
                timers.erase(p);
                Change(p, *id, Lamp(*id, true));
            } else if (i.on && (!timers.contains(p) || timers[p].expected != *id ||
                                timers[p].kind != TimerKind::LampOff)) {
                timers[p] = {tick + 4, TimerKind::LampOff, *id};
            } else if (!i.on)
                timers.erase(p);
        } else if (i.kind == Kind::Button && i.on &&
                   (!timers.contains(p) || timers[p].expected != *id ||
                    timers[p].kind != TimerKind::ReleaseButton)) {
            timers[p] = {tick + static_cast<uint64_t>(i.duration), TimerKind::ReleaseButton, *id};
        } else if (i.kind != Kind::Button || !i.on) {
            timers.erase(p);
        }
    }
    bool Redstone::Use(const BlockPos& p) {
        const uint64_t tick = clock.tick;
        const auto id = blocks.Read(p);
        if (!id)
            return false;
        const Info i = Describe(*id);
        if (i.kind == Kind::Lever) {
            Change(p, *id, SetState(*id, "open_bit", !i.on));
            return true;
        }
        if (i.kind == Kind::Repeater) {
            Change(p, *id, SetState(*id, "repeater_delay", static_cast<int32_t>((i.duration / 2) % 4)));
            return true;
        }
        if (i.kind == Kind::Comparator) {
            Change(p, *id, SetState(*id, "output_subtract_bit", !i.subtract));
            return true;
        }
        if (i.kind == Kind::Button) {
            if (!i.on) {
                const auto next = SetState(*id, "button_pressed_bit", true);
                Change(p, *id, next);
                if (next != *id)
                    timers[p] = {tick + static_cast<uint64_t>(i.duration), TimerKind::ReleaseButton, next};
            }
            return true;
        }
        return false;
    }
    bool Redstone::WindReaches(int dimension, const std::array<double, 3>& from,
                               const BlockPos& target) const {
        const double dx = target.x + 0.5 - from[0], dy = target.y + 0.5 - from[1],
                     dz = target.z + 0.5 - from[2];
        const int steps =
            std::max(1, static_cast<int>(std::ceil(std::sqrt(dx * dx + dy * dy + dz * dz) * 8)));
        for (int step = 1; step < steps; ++step) {
            const double t = static_cast<double>(step) / steps;
            const auto at =
                BlockPos::Containing(dimension, from[0] + dx * t, from[1] + dy * t, from[2] + dz * t);
            if (at == target)
                return true;
            const auto block = blocks.Read(at);
            if (!block || BlockSolid(*block))
                return false;
        }
        return true;
    }
    void Redstone::Blow(int dimension, double x, double y, double z) {
        constexpr double kRadius = 2.4;
        // Collected first, so that flipping one half of a door does not hide the other.
        std::set<BlockPos> targets;
        const auto low = BlockPos::Containing(dimension, x - kRadius, y - kRadius, z - kRadius);
        const auto high = BlockPos::Containing(dimension, x + kRadius, y + kRadius, z + kRadius);
        for (int bx = low.x; bx <= high.x; ++bx)
            for (int bz = low.z; bz <= high.z; ++bz)
                for (int by = low.y; by <= high.y; ++by) {
                    const BlockPos at{dimension, bx, by, bz};
                    const double dx = bx + 0.5 - x, dy = by + 0.5 - y, dz = bz + 0.5 - z;
                    const auto id = blocks.Read(at);
                    if (dx * dx + dy * dy + dz * dz > kRadius * kRadius || !id || !*id)
                        continue;
                    const Info i = Describe(*id);
                    if ((i.kind == Kind::Lever || i.kind == Kind::Button || i.kind == Kind::Openable ||
                         i.bell || i.candle) &&
                        WindReaches(dimension, {x, y, z}, at))
                        targets.insert(i.upper ? at.Down() : at);
                }
        for (const BlockPos& at : targets) {
            const auto id = blocks.Read(at);
            if (id && Describe(*id).bell)
                outside.rang(at);
            else
                WindUse(at);
        }
    }
    bool Redstone::WindUse(const BlockPos& p) {
        const auto id = blocks.Read(p);
        if (!id)
            return false;
        const Info i = Describe(*id);
        if (i.kind == Kind::Lever || i.kind == Kind::Button)
            return Use(p);
        if (i.candle) {
            const auto next = SetState(*id, "lit", false);
            Change(p, *id, next);
            return next != *id;
        }
        if (i.kind != Kind::Openable || i.upper || i.iron || Input(p, false) > 0)
            return false;
        if (i.door) {
            const auto upper = p.Up();
            const auto other = blocks.Read(upper);
            if (!other || !Describe(*other).upper || !SameName(*other, *id) || Input(upper, false) > 0)
                return false;
        }
        const auto next = SetState(*id, "open_bit", !i.on);
        if (next == *id)
            return false;
        Change(p, *id, next);
        outside.opened(p, !i.on);
        return true;
    }
    void Redstone::PlateContact(const BlockPos& p, bool living) {
        if (!haveCircuit)
            return;
        const auto id = blocks.Read(p);
        if (!id || !*id)
            return;
        const auto i = Describe(*id);
        if (i.kind != Kind::Plate || (i.livingOnly && !living))
            return;
        auto& count = plateContacts[p];
        if (count < 150)
            ++count;
    }
    void Redstone::Tick() {
        const uint64_t tick = clock.tick;
        // Update touched plates before the wire queue. Recheck released plates at
        // the end of their hold interval, without retaining every loaded plate.
        for (const auto& [p, count] : plateContacts) {
            const auto id = blocks.Read(p);
            if (!id)
                continue;
            const auto i = Describe(*id);
            if (i.kind != Kind::Plate)
                continue;
            const int level =
                i.plateDivisor ? std::min(15, (count + i.plateDivisor - 1) / i.plateDivisor) : 15;
            Change(p, *id, SetState(*id, "redstone_signal", static_cast<int32_t>(level)));
            activePlates[p] = tick + static_cast<uint64_t>(i.duration);
        }
        for (auto it = activePlates.begin(); it != activePlates.end();) {
            const auto id = blocks.Read(it->first);
            if (!id || Describe(*id).kind != Kind::Plate) {
                it = activePlates.erase(it);
                continue;
            }
            if (it->second <= tick && !plateContacts.contains(it->first)) {
                const auto p = it->first;
                it = activePlates.erase(it);
                Change(p, *id, SetState(*id, "redstone_signal", int32_t(0)));
            } else
                ++it;
        }
        plateContacts.clear();
        // Apply due timers after circuit updates, so a lamp repowered in the same tick stays on.
        const auto drain = [&](int budget) {
            while (budget-- > 0 && !queue.empty()) {
                const BlockPos p = queue.front();
                queue.pop_front();
                pending.erase(p);
                Update(p, tick);
            }
        };
        // A blocked extension can become possible after a change beyond the normal
        // two-block redstone notification radius. Retry a bounded number periodically.
        if (tick % 4 == 0) {
            int budget = 4096;
            for (auto p : blockedPistons) {
                Enqueue(p);
                if (--budget == 0)
                    break;
            }
        }
        drain(kMaxUpdates);
        std::vector<std::pair<BlockPos, Timer>> due;
        for (auto it = timers.begin(); it != timers.end();) {
            if (it->second.due <= tick) {
                due.push_back(*it);
                it = timers.erase(it);
            } else
                ++it;
        }
        for (const auto& [p, t] : due) {
            const auto id = blocks.Read(p);
            if (!id || *id != t.expected)
                continue;
            if (t.kind == TimerKind::PistonSwitch) {
                const auto i = Describe(*id);
                if (i.kind != Kind::Piston)
                    continue;
                const bool want = PistonPowered(p, i);
                if (want != PistonExtended(p, i)) {
                    if (PistonMove(p, i, want))
                        blockedPistons.erase(p);
                    else if (want)
                        blockedPistons.insert(p);
                }
            } else if (t.kind == TimerKind::ObserverOn) {
                const auto next = SetState(*id, "powered_bit", true);
                Change(p, *id, next);
                if (next != *id)
                    timers[p] = {tick + 2, TimerKind::ObserverOff, next};
            } else if (t.kind == TimerKind::ObserverOff) {
                Change(p, *id, SetState(*id, "powered_bit", false));
            } else if (t.kind == TimerKind::ComparatorSwitch) {
                const auto i = Describe(*id);
                if (i.kind != Kind::Comparator)
                    continue;
                const int desired = ComparatorInput(p, i), old = ComparatorLevel(p);
                if (desired)
                    comparatorOutput[p] = desired;
                else
                    comparatorOutput.erase(p);
                auto states = BlockRegistry::Instance().States(*id);
                for (auto& [key, value] : states)
                    if (key == "output_lit_bit")
                        value = desired > 0;
                const auto next =
                    With(*id, desired ? "minecraft:powered_comparator" : "minecraft:unpowered_comparator",
                         std::move(states));
                Change(p, *id, next);
                if (old != desired)
                    Notify(p);
            } else if (t.kind == TimerKind::ReleaseButton)
                Change(p, *id, SetState(*id, "button_pressed_bit", false));
            else if (t.kind == TimerKind::LampOff) {
                if (Input(p, false) == 0)
                    Change(p, *id, Lamp(*id, false));
            } else {
                const Info i = Describe(*id);
                if (t.kind == TimerKind::RepeaterSwitch && RepeaterLocked(p, i))
                    continue;
                const bool desired =
                    t.kind == TimerKind::RepeaterSwitch ? RepeaterInput(p, i) > 0 : !TorchPowered(p, i);
                if (desired != i.on) {
                    const char* name =
                        t.kind == TimerKind::RepeaterSwitch
                            ? (desired ? "minecraft:powered_repeater" : "minecraft:unpowered_repeater")
                            : (desired ? "minecraft:redstone_torch" : "minecraft:unlit_redstone_torch");
                    Change(p, *id, With(*id, name, BlockRegistry::Instance().States(*id)));
                }
            }
        }
        drain(kMaxUpdates);
    }
}
