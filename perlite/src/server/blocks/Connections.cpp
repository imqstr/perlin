#include "server/blocks/Connections.hpp"

#include "server/level/Dimensions.hpp"
#include "world/level/block/BlockCatalog.hpp"
#include "world/level/block/Blocks.hpp"
#include "world/level/levelgen/bedrock/BlockTraits.hpp"

#include <algorithm>
#include <array>
#include <string>

namespace perlin::server {
    namespace {
        using Joint = BlockRules::Joint;

        // north, east, south, west
        constexpr std::array<std::array<int, 3>, 4> kSides{{{0, 0, -1}, {1, 0, 0}, {0, 0, 1}, {-1, 0, 0}}};
        constexpr const char* kConnection[4] = {"minecraft:connection_north", "minecraft:connection_east",
                                                "minecraft:connection_south", "minecraft:connection_west"};
        constexpr const char* kWallSide[4] = {"wall_connection_type_north", "wall_connection_type_east",
                                              "wall_connection_type_south", "wall_connection_type_west"};

        // A state that is a bool in some blocks and a number in others.
        bool IsOn(uint16_t id, std::string_view key) {
            const auto& all = bedrock::Blocks::Get();
            return all.Flag(id, key) || all.Int(id, key) == 1;
        }

        // A fence gate is joined when it lies across the line between the two blocks.
        bool GateAcross(uint16_t gate, int side) {
            const auto direction = bedrock::Blocks::Get().Int(gate, "direction"); // south, west, north, east
            const bool alongX = direction == 0 || direction == 2;
            return alongX == (side == 1 || side == 3);
        }

        void Put(StateList& states, std::string_view key, bool on) {
            for (auto& [k, v] : states)
                if (k == key)
                    v = std::holds_alternative<bool>(v) ? StateValue(on) : StateValue(int32_t{on});
        }
        void Put(StateList& states, std::string_view key, const char* text) {
            for (auto& [k, v] : states)
                if (k == key)
                    v = std::string(text);
        }

        // Every state the block has: a structure or a plugin may write it without its connections.
        StateList AllStates(uint16_t block, const std::string& name) {
            const auto& registry = BlockRegistry::Instance();
            StateList states = registry.States(BlockCatalog::Instance().DefaultBlock(name));
            const StateList own = registry.States(block);
            if (states.empty())
                return own;
            for (const auto& [key, value] : own)
                for (auto& [k, v] : states)
                    if (k == key)
                        v = value;
            return states;
        }
    }

    Connections::Connections(LevelBlocks& blocks, const Dimensions& dimensions, const BlockRuleTable& rules)
        : blocks(blocks), dimensions(dimensions), rules(rules) {}

    bool Connections::Connects(uint16_t block) const {
        const Joint joint = rules[block].joint;
        return joint == Joint::Pane || joint == Joint::WoodFence || joint == Joint::NetherFence ||
               joint == Joint::Wall;
    }

    bool Connections::Joins(Joint mine, uint16_t neighbour, int side) const {
        const Joint joint = rules[neighbour].joint;
        if (joint == Joint::Sturdy)
            return true;
        if (mine == Joint::Pane)
            return joint == Joint::Pane || joint == Joint::Wall;
        if (joint == Joint::Gate)
            return GateAcross(neighbour, side);
        return joint == mine || (mine == Joint::Wall && joint == Joint::Pane);
    }

    // Whether the block above a wall covers the given side, which makes that side tall.
    bool Connections::Covers(uint16_t above, int side) const {
        switch (rules[above].joint) {
        case Joint::Sturdy:
        case Joint::Refused:
            return true;
        case Joint::Wall: {
            const std::string* type = bedrock::Blocks::Get().Text(above, kWallSide[side]);
            return type && *type != "none";
        }
        case Joint::Pane:
        case Joint::WoodFence:
        case Joint::NetherFence:
            return IsOn(above, kConnection[side]);
        case Joint::Gate:
            return GateAcross(above, side);
        default:
            return false;
        }
    }

    uint16_t Connections::StateAt(const BlockPos& at, uint16_t self) const {
        const Joint mine = rules[self].joint;
        std::array<bool, 4> joins;
        for (int side = 0; side < 4; side++)
            joins[side] =
                Joins(mine, blocks.Read(at.Offset(kSides[side])).value_or(BlockRegistry::kAir), side);
        const std::string name = BlockRegistry::Instance().Name(self);
        StateList states = AllStates(self, name);
        if (mine != Joint::Wall) {
            for (int side = 0; side < 4; side++)
                Put(states, kConnection[side], joins[side]);
            return BlockRegistry::Instance().Intern(name, std::move(states));
        }
        const uint16_t above = blocks.Read(at.Up()).value_or(BlockRegistry::kAir);
        std::array<bool, 4> tall;
        for (int side = 0; side < 4; side++) {
            tall[side] = joins[side] && Covers(above, side);
            Put(states, kWallSide[side], !joins[side] ? "none" : tall[side] ? "tall" : "short");
        }
        const Joint top = rules[above].joint;
        const bool straight = joins[0] == joins[2] && joins[1] == joins[3] && (joins[0] || joins[1]);
        const bool tallLine = (tall[0] && tall[2]) || (tall[1] && tall[3]);
        const bool post =
            (top == Joint::Wall && IsOn(above, "wall_post_bit")) || !straight ||
            (!tallLine && (top == Joint::WallTop || top == Joint::Sturdy || top == Joint::Refused));
        Put(states, "wall_post_bit", post);
        return BlockRegistry::Instance().Intern(name, std::move(states));
    }

    void Connections::Refresh(const BlockPos& at) {
        const auto current = blocks.Read(at);
        if (!current || !Connects(*current))
            return;
        if (const uint16_t next = StateAt(at, *current); next != *current)
            blocks.Write(at, next, BlockWrite::Clients);
    }

    void Connections::OnBlockChanged(const BlockChange& change) {
        Refresh(change.at);
        for (const auto& side : kSides)
            Refresh(change.at.Offset(side));
        Refresh(change.at.Down()); // a wall's height and post follow what stands on it
    }

    void Connections::JoinChunk(int dimension, ChunkPos pos) {
        const ChunkManager* world = dimensions.Loaded(dimension);
        const auto entry = world ? world->Peek(pos) : nullptr;
        if (!entry)
            return;
        const DimensionRange range = RangeOf(dimension);
        const ChunkColumn& column = entry->column;
        const auto connects = [this](uint16_t block) {
            return Connects(block);
        };
        // Top down, so a wall sees the finished state of the wall above it.
        const int last = range.FirstSection() + range.SectionCount() - 1;
        for (int section = last; section >= range.FirstSection(); section--) {
            if (!column.SectionAt(section).MayContain(connects))
                continue;
            for (int y = kMinY + section * 16 + 15; y >= kMinY + section * 16; y--)
                for (int x = 0; x < 16; x++)
                    for (int z = 0; z < 16; z++)
                        if (Connects(column.Get(x, y, z)))
                            Refresh({dimension, pos.x * 16 + x, y, pos.z * 16 + z});
        }
        for (const auto& [dx, dy, dz] : kSides) {
            const ChunkPos other{pos.x + dx, pos.z + dz};
            const ChunkColumn* beside = world->Column(other.x, other.z);
            if (!beside)
                continue;
            for (int i = 0; i < 16; i++) {
                const int x = dx == 0 ? i : dx > 0 ? 0 : 15;
                const int z = dz == 0 ? i : dz > 0 ? 0 : 15;
                bool found = false;
                for (int section = last; section >= range.FirstSection(); section--) {
                    if (!beside->SectionAt(section).MayContain(connects))
                        continue;
                    found = true;
                    for (int y = kMinY + section * 16 + 15; y >= kMinY + section * 16; y--)
                        if (Connects(beside->Get(x, y, z)))
                            Refresh({dimension, other.x * 16 + x, y, other.z * 16 + z});
                }
                if (!found)
                    break;
            }
        }
    }
}
