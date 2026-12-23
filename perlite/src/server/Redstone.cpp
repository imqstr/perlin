#include "server/Redstone.hpp"
#include "world/level/block/BlockCatalog.hpp"
#include "world/level/block/Blocks.hpp"

#include <algorithm>
#include <string_view>

namespace perlin::server {
    namespace {
        using Pos = Redstone::Pos;
        constexpr int kMaxUpdates = 32768;
        constexpr int kSides[6][3] = {{0, 0, -1}, {0, 0, 1}, {-1, 0, 0}, {1, 0, 0}, {0, -1, 0}, {0, 1, 0}};
        constexpr const char* kWireState[4] = {"redstone_north", "redstone_south", "redstone_west",
                                               "redstone_east"};
        Pos Offset(Pos p, int x, int y, int z) {
            p.x += x;
            p.y += y;
            p.z += z;
            return p;
        }
        Pos Offset(Pos p, const int* v) {
            return Offset(p, v[0], v[1], v[2]);
        }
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
        uint16_t Lamp(uint16_t id, bool on) {
            return With(id, on ? "minecraft:lit_redstone_lamp" : "minecraft:redstone_lamp", {});
        }
    }

    Redstone::Info Redstone::Describe(uint16_t id) {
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
        haveCircuit |= r.kind != Kind::Other;
        info.emplace(id, r);
        return r;
    }
    bool Redstone::Relevant(uint16_t id) {
        return id != BlockRegistry::kAir && Describe(id).kind != Kind::Other;
    }
    bool Redstone::Automation(uint16_t id) {
        return id != BlockRegistry::kAir && Describe(id).kind == Kind::Automation;
    }
    void Redstone::Enqueue(Pos p) {
        if (pending.insert(p).second)
            queue.push_back(p);
    }
    void Redstone::Notify(Pos p) {
        // Include stepped wires and the blocks on the far side of a strongly powered conductor.
        Enqueue(p);
        for (const auto& side : kSides) {
            const Pos q = Offset(p, side);
            Enqueue(q);
            for (const auto& second : kSides)
                Enqueue(Offset(q, second));
        }
    }
    void Redstone::NotifyChanged(Pos p, uint16_t old, uint16_t next, const Access& a) {
        if (old == next)
            return;
        if (!old && !next)
            return;
        const auto before = Describe(old), after = Describe(next);
        if (before.kind == Kind::Openable &&
            (after.kind != Kind::Openable || before.upper != after.upper ||
             BlockRegistry::Instance().Name(old) != BlockRegistry::Instance().Name(next))) {
            poweredOpenables.erase(before.upper ? Offset(p, 0, -1, 0) : p);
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
                const Pos q = Offset(p, side);
                const auto id = a.read(q);
                if (!id)
                    continue;
                const auto i = Describe(*id);
                if (i.kind == Kind::Observer && Offset(q, i.support.data()) == p) {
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
        const auto check = [&](Pos q) {
            if (pending.contains(q))
                return;
            const auto id = a.read(q);
            if (id && Relevant(*id))
                Enqueue(q);
        };
        for (const auto& side : kSides) {
            const Pos q = Offset(p, side);
            check(q);
            for (const auto& second : kSides)
                check(Offset(q, second));
        }
    }
    void Redstone::Change(Pos p, uint16_t old, uint16_t id, const Access& a) {
        if (old == id)
            return;
        a.write(p, id);
        NotifyChanged(p, old, id, a);
    }
    int Redstone::DirectPower(Pos source, Pos target, const Access& a, bool strongOnly) {
        const auto id = a.read(source);
        if (!id)
            return 0;
        const Info i = Describe(*id);
        switch (i.kind) {
        case Kind::Block:
            return strongOnly ? 0 : 15;
        case Kind::Lever:
        case Kind::Button:
            return !strongOnly || Offset(source, i.support.data()) == target ? i.power : 0;
        case Kind::Repeater:
        case Kind::Observer:
        case Kind::Comparator:
            return Offset(source, -i.support[0], -i.support[1], -i.support[2]) == target
                       ? (i.kind == Kind::Comparator ? ComparatorLevel(source) : i.power)
                       : 0;
        case Kind::Torch:
            if (Offset(source, i.support.data()) == target)
                return 0;
            return !strongOnly || Offset(source, 0, 1, 0) == target ? i.power : 0;
        case Kind::TrappedChest:
            return a.trappedViewers && (!strongOnly || Offset(source, 0, -1, 0) == target)
                       ? std::clamp(a.trappedViewers(source), 0, 15)
                       : 0;
        case Kind::Plate:
        case Kind::OtherSource:
            return !strongOnly || Offset(source, 0, -1, 0) == target ? i.power : 0;
        default:
            return 0;
        }
    }
    int Redstone::WirePower(Pos source, Pos target, const Access& a) {
        const auto id = a.read(source);
        if (!id || Describe(*id).kind != Kind::Wire)
            return 0;
        if (source.y == target.y + 1 && source.x == target.x && source.z == target.z)
            return Describe(*id).power;
        if (source.y != target.y)
            return 0;
        const auto states = BlockRegistry::Instance().States(*id);
        for (int k = 0; k < 4; ++k)
            if (Offset(source, kSides[k]) == target && Text(states, kWireState[k]) != "none")
                return Describe(*id).power;
        return 0;
    }
    int Redstone::Input(Pos p, const Access& a, bool wire) {
        int power = 0;
        for (const auto& side : kSides) {
            const Pos q = Offset(p, side);
            const auto id = a.read(q);
            if (!id)
                continue;
            power = std::max(power, DirectPower(q, p, a, false));
            if (!wire)
                power = std::max(power, WirePower(q, p, a));
            if (a.solid(*id))
                for (const auto& second : kSides)
                    power = std::max(power, DirectPower(Offset(q, second), q, a, true));
        }
        return power;
    }
    int Redstone::RepeaterInput(Pos p, const Info& i, const Access& a) {
        const Pos q = Offset(p, i.support.data());
        int power = std::max(DirectPower(q, p, a, false), WirePower(q, p, a));
        if (const auto id = a.read(q); id && a.solid(*id))
            for (const auto& side : kSides) {
                const Pos from = Offset(q, side);
                power = std::max(power, DirectPower(from, q, a, true));
                power = std::max(power, WirePower(from, q, a));
            }
        return power;
    }
    int Redstone::ComparatorLevel(Pos p) const {
        const auto it = comparatorOutput.find(p);
        return it == comparatorOutput.end() ? 0 : it->second;
    }
    int Redstone::ComparatorInput(Pos p, const Info& i, const Access& a) {
        const Pos back = Offset(p, i.support.data());
        int rear = RepeaterInput(p, i, a);
        if (a.analog) {
            if (auto level = a.analog(back))
                rear = *level;
            else if (rear < 15)
                if (auto id = a.read(back); id && a.solid(*id))
                    if (auto level = a.analog(Offset(back, i.support.data())))
                        rear = *level;
        }
        int sidePower = 0;
        for (int sign : {-1, 1}) {
            const Pos q = Offset(p, sign * i.support[2], 0, sign * i.support[0]);
            const auto id = a.read(q);
            if (!id)
                continue;
            const auto n = Describe(*id);
            if (n.kind == Kind::Wire)
                sidePower = std::max(sidePower, n.power);
            // BDS 1.26.65.1 ignores a directly adjacent redstone block on the
            // comparator side, while a side wire powered by that block counts.
            else if (n.kind == Kind::Repeater || n.kind == Kind::Comparator || n.kind == Kind::Observer)
                sidePower = std::max(sidePower, DirectPower(q, p, a, false));
        }
        rear = std::clamp(rear, 0, 15);
        return i.subtract ? std::max(0, rear - sidePower) : rear >= sidePower ? rear : 0;
    }
    bool Redstone::RepeaterLocked(Pos p, const Info& i, const Access& a) {
        for (int sign : {-1, 1}) {
            const Pos q = Offset(p, sign * i.support[2], 0, sign * i.support[0]);
            const auto id = a.read(q);
            if (id && Describe(*id).kind == Kind::Repeater && DirectPower(q, p, a, false) > 0)
                return true;
        }
        return false;
    }
    bool Redstone::TorchPowered(Pos p, const Info& i, const Access& a) {
        const Pos support = Offset(p, i.support.data());
        for (const auto& side : kSides) {
            const Pos q = Offset(support, side);
            if (q == p)
                continue;
            if (DirectPower(q, support, a, true) > 0 || WirePower(q, support, a) > 0)
                return true;
        }
        return false;
    }
    bool Redstone::PistonPowered(Pos p, const Info& i, const Access& a) {
        const auto front = Offset(p, i.support.data());
        for (const auto& side : kSides) {
            const auto q = Offset(p, side);
            if (q == front)
                continue;
            if (DirectPower(q, p, a, false) > 0 || WirePower(q, p, a) > 0)
                return true;
            const auto id = a.read(q);
            if (id && a.solid(*id))
                for (const auto& second : kSides)
                    if (DirectPower(Offset(q, second), q, a, true) > 0)
                        return true;
        }
        return false;
    }
    bool Redstone::PistonExtended(Pos p, const Info& i, const Access& a) {
        const auto id = a.read(Offset(p, i.support.data()));
        if (!id)
            return false;
        const auto head = Describe(*id);
        return head.kind == Kind::PistonHead && head.support == i.support && head.sticky == i.sticky;
    }
    bool Redstone::PistonMovable(Pos p, uint16_t id, const Access& a) {
        if (!id || !a.solid(id))
            return false;
        if (a.pistonMovable && !a.pistonMovable(p, id))
            return false;
        const auto name = BlockRegistry::Instance().Name(id);
        if (!name.starts_with("minecraft:"))
            return false;
        const auto n = std::string_view(name).substr(10);
        // Intentionally limit the initial stable-state engine to ordinary full blocks.
        // Slime/honey adhesion, fragile blocks and block-entity relocation need a
        // separate transaction and cannot safely be implemented by copying an ID.
        return n == "stone" || n == "cobblestone" || n == "dirt" || n == "grass_block" || n == "sand" ||
               n == "red_sand" || n == "gravel" || n == "andesite" || n == "diorite" || n == "granite" ||
               n == "deepslate" || n == "cobbled_deepslate" || n == "netherrack" || n == "end_stone" ||
               n == "calcite" || n == "tuff" || n == "mud" || n == "packed_mud" || n == "clay" ||
               n == "glass" || n == "brick_block" || n == "sandstone" || n == "red_sandstone" ||
               n == "bookshelf" || n == "quartz_block" || n == "redstone_block" || n == "coal_block" ||
               n == "iron_block" || n == "gold_block" || n == "diamond_block" || n == "emerald_block" ||
               n == "lapis_block" || n == "netherite_block" || n == "copper_block" || n == "wool" ||
               n == "terracotta" || n == "concrete" || n == "concrete_powder" || n.ends_with("_planks") ||
               n.ends_with("_log") || n.ends_with("_wood") || n.ends_with("_stem") ||
               n.ends_with("_hyphae") || n.ends_with("_terracotta") || n.ends_with("_wool") ||
               n.ends_with("_concrete") || n.ends_with("_concrete_powder") || n.ends_with("_ore") ||
               n.ends_with("_stained_glass") || n.ends_with("_bricks");
    }
    bool Redstone::PistonMove(Pos p, const Info& i, bool extend, const Access& a) {
        const auto at = [&](int n) {
            return Offset(p, i.support[0] * n, i.support[1] * n, i.support[2] * n);
        };
        const auto front = a.read(at(1));
        if (!front)
            return false;
        if (extend) {
            const auto base = a.read(p);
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
            std::array<uint16_t, 14> blocks{};
            int end = 1;
            // Fully preflight the chain before changing a single cell. At most 12
            // blocks; the 13th position must be empty and loaded.
            for (; end <= 13; ++end) {
                const auto id = a.read(at(end));
                if (!id)
                    return false;
                blocks[end] = *id;
                if (!*id)
                    break;
                if (end == 13 || !PistonMovable(at(end), *id, a))
                    return false;
            }
            for (int n = end; n >= 2; --n)
                Change(at(n), blocks[n], blocks[n - 1], a);
            Change(at(1), blocks[1], head, a);
        } else {
            // A sticky piston only pulls the directly adjacent supported full block.
            const auto pull = a.read(at(2));
            if (i.sticky && pull && PistonMovable(at(2), *pull, a)) {
                Change(at(1), *front, *pull, a);
                Change(at(2), *pull, 0, a);
            } else
                Change(at(1), *front, 0, a);
        }
        return true;
    }
    void Redstone::Update(Pos p, uint64_t tick, const Access& a) {
        const auto id = a.read(p);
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
                const auto lower = Offset(p, 0, -1, 0);
                const auto b = a.read(lower);
                if (b && !Describe(*b).upper &&
                    BlockRegistry::Instance().Name(*b) == BlockRegistry::Instance().Name(*id))
                    Enqueue(lower);
                return;
            }
            bool powered = Input(p, a, false) > 0;
            if (i.door) {
                const auto upper = Offset(p, 0, 1, 0);
                const auto b = a.read(upper);
                if (!b || !Describe(*b).upper ||
                    BlockRegistry::Instance().Name(*b) != BlockRegistry::Instance().Name(*id)) {
                    poweredOpenables.erase(p);
                    return;
                }
                powered = powered || Input(upper, a, false) > 0;
            }
            const bool was = poweredOpenables.contains(p);
            if (powered)
                poweredOpenables.insert(p);
            else
                poweredOpenables.erase(p);
            // React to power transitions, not unrelated updates to manually opened blocks.
            if (powered != was && powered != i.on) {
                const auto next = SetState(*id, "open_bit", powered);
                Change(p, *id, next, a);
                if (next != *id && a.openSound)
                    a.openSound(p, powered);
            }
            return;
        }
        if (i.kind == Kind::Tnt) {
            if (a.primeTnt && Input(p, a, false) > 0 && a.primeTnt(p))
                Change(p, *id, 0, a);
            return;
        }
        if (i.kind == Kind::PistonHead) {
            const auto base = a.read(Offset(p, -i.support[0], -i.support[1], -i.support[2]));
            if (base) {
                const auto b = Describe(*base);
                if (b.kind != Kind::Piston || b.support != i.support || b.sticky != i.sticky)
                    Change(p, *id, 0, a);
            }
            return;
        }
        if (i.kind == Kind::Piston) {
            const bool want = PistonPowered(p, i, a), extended = PistonExtended(p, i, a);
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
            const int desired = ComparatorInput(p, i, a);
            if (desired != ComparatorLevel(p) || (desired > 0) != i.on) {
                if (!timers.contains(p) || timers[p].expected != *id)
                    timers[p] = {tick + 2, TimerKind::ComparatorSwitch, *id};
            } else
                timers.erase(p);
            return;
        }
        if (i.kind == Kind::Bulb) {
            const bool powered = Input(p, a, false) > 0;
            if (powered != i.on) {
                auto next = SetState(*id, "powered_bit", powered);
                if (powered)
                    next = SetState(next, "lit", Number(BlockRegistry::Instance().States(*id), "lit") == 0);
                Change(p, *id, next, a);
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
            int power = Input(p, a, true);
            const auto above = a.read(Offset(p, 0, 1, 0));
            const bool canClimb = above && !a.solid(*above);
            std::array<std::string, 4> connections{"none", "none", "none", "none"};
            for (int k = 0; k < 4; k++) {
                const Pos q = Offset(p, kSides[k]);
                const auto neighbor = a.read(q);
                if (!neighbor)
                    continue;
                const Info n = Describe(*neighbor);
                if (n.kind == Kind::Wire) {
                    connections[k] = "side";
                    power = std::max(power, n.power - 1);
                } else if ((n.kind == Kind::Repeater || n.kind == Kind::Comparator ||
                            n.kind == Kind::Observer) &&
                           (Offset(q, n.support.data()) == p ||
                            Offset(q, -n.support[0], -n.support[1], -n.support[2]) == p)) {
                    connections[k] = "side";
                } else if (n.kind == Kind::Block || n.kind == Kind::Lever || n.kind == Kind::Button ||
                           n.kind == Kind::Torch || n.kind == Kind::Plate || n.kind == Kind::OtherSource ||
                           n.kind == Kind::Automation || n.kind == Kind::TrappedChest) {
                    connections[k] = "side";
                } else if (a.solid(*neighbor) && canClimb) {
                    const auto upper = a.read(Offset(q, 0, 1, 0));
                    if (upper && Describe(*upper).kind == Kind::Wire) {
                        connections[k] = "up";
                        power = std::max(power, Describe(*upper).power - 1);
                    }
                } else if (!a.solid(*neighbor)) {
                    const auto lower = a.read(Offset(q, 0, -1, 0));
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
            Change(p, *id, With(*id, "minecraft:redstone_wire", std::move(states)), a);
        } else if (i.kind == Kind::Repeater || i.kind == Kind::Torch) {
            const bool desired =
                i.kind == Kind::Repeater ? RepeaterInput(p, i, a) > 0 : !TorchPowered(p, i, a);
            const auto kind = i.kind == Kind::Repeater ? TimerKind::RepeaterSwitch : TimerKind::TorchSwitch;
            if (i.kind == Kind::Repeater && RepeaterLocked(p, i, a)) {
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
            if (Input(p, a, false) > 0) {
                timers.erase(p);
                Change(p, *id, Lamp(*id, true), a);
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
    bool Redstone::Use(Pos p, uint64_t tick, const Access& a) {
        const auto id = a.read(p);
        if (!id)
            return false;
        const Info i = Describe(*id);
        if (i.kind == Kind::Lever) {
            Change(p, *id, SetState(*id, "open_bit", !i.on), a);
            return true;
        }
        if (i.kind == Kind::Repeater) {
            Change(p, *id, SetState(*id, "repeater_delay", static_cast<int32_t>((i.duration / 2) % 4)), a);
            return true;
        }
        if (i.kind == Kind::Comparator) {
            Change(p, *id, SetState(*id, "output_subtract_bit", !i.subtract), a);
            return true;
        }
        if (i.kind == Kind::Button) {
            if (!i.on) {
                const auto next = SetState(*id, "button_pressed_bit", true);
                Change(p, *id, next, a);
                if (next != *id)
                    timers[p] = {tick + static_cast<uint64_t>(i.duration), TimerKind::ReleaseButton, next};
            }
            return true;
        }
        return false;
    }
    bool Redstone::WindUse(Pos p, uint64_t tick, const Access& a) {
        const auto id = a.read(p);
        if (!id)
            return false;
        const auto i = Describe(*id);
        if (i.kind == Kind::Lever || i.kind == Kind::Button)
            return Use(p, tick, a);
        const auto name = BlockRegistry::Instance().Name(*id);
        if (name.ends_with("candle") || name.ends_with("candle_cake")) {
            const auto next = SetState(*id, "lit", false);
            if (next == *id)
                return false;
            Change(p, *id, next, a);
            return true;
        }
        if (i.kind != Kind::Openable || i.upper || name == "minecraft:iron_door" ||
            name == "minecraft:iron_trapdoor")
            return false;
        if (Input(p, a, false) > 0)
            return false;
        if (i.door) {
            const auto upper = Offset(p, 0, 1, 0);
            const auto other = a.read(upper);
            if (!other || !Describe(*other).upper || BlockRegistry::Instance().Name(*other) != name ||
                Input(upper, a, false) > 0)
                return false;
        }
        const auto next = SetState(*id, "open_bit", !i.on);
        if (next == *id)
            return false;
        Change(p, *id, next, a);
        if (a.openSound)
            a.openSound(p, !i.on);
        return true;
    }
    void Redstone::PlateContact(Pos p, bool living, const Access& a) {
        if (!haveCircuit)
            return;
        const auto id = a.read(p);
        if (!id || !*id)
            return;
        const auto i = Describe(*id);
        if (i.kind != Kind::Plate || (i.livingOnly && !living))
            return;
        auto& count = plateContacts[p];
        if (count < 150)
            ++count;
    }
    void Redstone::Tick(uint64_t tick, const Access& a) {
        // Update touched plates before the wire queue. Recheck released plates at
        // the end of their hold interval, without retaining every loaded plate.
        for (const auto& [p, count] : plateContacts) {
            const auto id = a.read(p);
            if (!id)
                continue;
            const auto i = Describe(*id);
            if (i.kind != Kind::Plate)
                continue;
            const int level =
                i.plateDivisor ? std::min(15, (count + i.plateDivisor - 1) / i.plateDivisor) : 15;
            Change(p, *id, SetState(*id, "redstone_signal", static_cast<int32_t>(level)), a);
            activePlates[p] = tick + static_cast<uint64_t>(i.duration);
        }
        for (auto it = activePlates.begin(); it != activePlates.end();) {
            const auto id = a.read(it->first);
            if (!id || Describe(*id).kind != Kind::Plate) {
                it = activePlates.erase(it);
                continue;
            }
            if (it->second <= tick && !plateContacts.contains(it->first)) {
                const auto p = it->first;
                it = activePlates.erase(it);
                Change(p, *id, SetState(*id, "redstone_signal", int32_t(0)), a);
            } else
                ++it;
        }
        plateContacts.clear();
        // Apply due timers after circuit updates, so a lamp repowered in the same tick stays on.
        const auto drain = [&](int budget) {
            while (budget-- > 0 && !queue.empty()) {
                const Pos p = queue.front();
                queue.pop_front();
                pending.erase(p);
                Update(p, tick, a);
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
        std::vector<std::pair<Pos, Timer>> due;
        for (auto it = timers.begin(); it != timers.end();) {
            if (it->second.due <= tick) {
                due.push_back(*it);
                it = timers.erase(it);
            } else
                ++it;
        }
        for (const auto& [p, t] : due) {
            const auto id = a.read(p);
            if (!id || *id != t.expected)
                continue;
            if (t.kind == TimerKind::PistonSwitch) {
                const auto i = Describe(*id);
                if (i.kind != Kind::Piston)
                    continue;
                const bool want = PistonPowered(p, i, a);
                if (want != PistonExtended(p, i, a)) {
                    if (PistonMove(p, i, want, a))
                        blockedPistons.erase(p);
                    else if (want)
                        blockedPistons.insert(p);
                }
            } else if (t.kind == TimerKind::ObserverOn) {
                const auto next = SetState(*id, "powered_bit", true);
                Change(p, *id, next, a);
                if (next != *id)
                    timers[p] = {tick + 2, TimerKind::ObserverOff, next};
            } else if (t.kind == TimerKind::ObserverOff) {
                Change(p, *id, SetState(*id, "powered_bit", false), a);
            } else if (t.kind == TimerKind::ComparatorSwitch) {
                const auto i = Describe(*id);
                if (i.kind != Kind::Comparator)
                    continue;
                const int desired = ComparatorInput(p, i, a), old = ComparatorLevel(p);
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
                Change(p, *id, next, a);
                if (old != desired)
                    Notify(p);
            } else if (t.kind == TimerKind::ReleaseButton)
                Change(p, *id, SetState(*id, "button_pressed_bit", false), a);
            else if (t.kind == TimerKind::LampOff) {
                if (Input(p, a, false) == 0)
                    Change(p, *id, Lamp(*id, false), a);
            } else {
                const Info i = Describe(*id);
                if (t.kind == TimerKind::RepeaterSwitch && RepeaterLocked(p, i, a))
                    continue;
                const bool desired =
                    t.kind == TimerKind::RepeaterSwitch ? RepeaterInput(p, i, a) > 0 : !TorchPowered(p, i, a);
                if (desired != i.on) {
                    const char* name =
                        t.kind == TimerKind::RepeaterSwitch
                            ? (desired ? "minecraft:powered_repeater" : "minecraft:unpowered_repeater")
                            : (desired ? "minecraft:redstone_torch" : "minecraft:unlit_redstone_torch");
                    Change(p, *id, With(*id, name, BlockRegistry::Instance().States(*id)), a);
                }
            }
        }
        drain(kMaxUpdates);
    }
    void Redstone::Clear() {
        queue.clear();
        pending.clear();
        timers.clear();
        plateContacts.clear();
        activePlates.clear();
        comparatorOutput.clear();
        observerChanges.clear();
        blockedPistons.clear();
        poweredOpenables.clear();
        info.clear();
        haveCircuit = false;
        havePlate = false;
        haveObserver = false;
    }
}
