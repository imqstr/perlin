#include "server/blocks/Fluids.hpp"

#include "network/session/Session.hpp"
#include "server/blocks/BlockDrops.hpp"
#include "server/player/PlayerList.hpp"
#include "world/actor/BlockShape.hpp"
#include "world/level/block/BlockCatalog.hpp"
#include "world/level/block/Blocks.hpp"
#include "world/level/block/Waterlog.hpp"

#include <algorithm>
#include <array>

namespace perlin::server {
    namespace {
        // At most this many a tick, so that a flood never stalls the server.
        constexpr size_t kBudget = 8192;
        constexpr int kFalling = 8;
        constexpr int kNoDrop = 1000, kClosed = 2000;
        constexpr std::array<std::array<int, 3>, 4> kSides{{{0, 0, -1}, {0, 0, 1}, {-1, 0, 0}, {1, 0, 0}}};
    }

    // How one fluid block spreads sideways.
    struct Fluids::Flow {
        const Fluids& fluids;
        Kind kind;
        int loss;  // depth lost with every block
        int reach; // how far it looks for a drop

        const BlockRules& RulesAt(const BlockPos& at) const {
            static const BlockRules kWalled{};
            const auto block = fluids.blocks.Read(at);
            return block ? fluids.table[*block] : kWalled;
        }
        bool Enters(const BlockRules& there) const {
            return there.fluid == Kind::None ? there.Is(BlockRules::Washable)
                                             : there.fluid == kind && there.fluidDepth != 0;
        }
        // Steps to the nearest drop when going out from `at`, not back over side `from`.
        int Slope(const BlockPos& at, int distance, int from) const {
            int best = kNoDrop;
            for (int side = 0; side < 4; side++) {
                if (side == from)
                    continue;
                const BlockPos next = at.Offset(kSides[side]);
                if (!Enters(RulesAt(next)))
                    continue;
                if (Enters(RulesAt(next.Down())))
                    return distance;
                if (distance < reach)
                    best = std::min(best, Slope(next, distance + 1, side ^ 1));
            }
            return best;
        }
    };

    Fluids::Fluids(LevelBlocks& blocks, const BlockRuleTable& table, BlockDrops& drops,
                   const PlayerList& players)
        : blocks(blocks), table(table), drops(drops), players(players) {}

    uint16_t Fluids::Block(Kind kind, int depth) {
        static constexpr const char* kNames[2][2] = {{"minecraft:water", "minecraft:flowing_water"},
                                                     {"minecraft:lava", "minecraft:flowing_lava"}};
        static std::array<uint16_t, 2 * 16> known{};
        uint16_t& block = known[static_cast<size_t>((kind == Kind::Lava) * 16 + depth)];
        if (block == BlockRegistry::kAir)
            block = BlockRegistry::Instance().Intern(kNames[kind == Kind::Lava][depth != 0],
                                                     {{"liquid_depth", static_cast<int32_t>(depth)}});
        return block;
    }

    Fluids::Level Fluids::LevelAt(const BlockPos& at) const {
        const auto block = blocks.Read(at);
        if (!block)
            return {};
        if (const BlockRules& r = table[*block]; r.fluid != Kind::None)
            return {r.fluid, r.fluidDepth};
        const bool wet = waterlog::Holds(*block) && blocks.ReadLiquid(at) != BlockRegistry::kAir;
        return {wet ? Kind::Water : Kind::None, 0};
    }

    void Fluids::Wake(const BlockPos& at) {
        const auto look = [this](const BlockPos& p) {
            const Kind kind = LevelAt(p).kind;
            if (kind != Kind::None)
                blocks.Schedule(BlockTick::Flow, p,
                                kind == Kind::Water      ? 5
                                : p.dimension == kNether ? 10
                                                         : 30);
        };
        look(at);
        for (const int face : {5, 4, 1, 0, 3, 2})
            look(at.Beside(face));
    }

    void Fluids::Tick() {
        for (const BlockPos& at : blocks.TakeDue(BlockTick::Flow, kBudget))
            FlowAt(at);
    }

    void Fluids::Fizz(const BlockPos& at, const char* into) {
        blocks.Write(at, BlockCatalog::Instance().DefaultBlock(into));
        for (Session* s : players.In(at.dimension))
            s->PlaySound("Fizz", at.x + 0.5, at.y + 0.5, at.z + 0.5);
    }

    // Lava that touches water hardens: a source to obsidian, flowing lava to cobblestone.
    bool Fluids::Harden(const BlockPos& at, int depth) {
        for (int face = 1; face < 6; face++)
            if (LevelAt(at.Beside(face)).kind == Kind::Water) {
                Fizz(at, depth == 0 ? "minecraft:obsidian" : "minecraft:cobblestone");
                return true;
            }
        return false;
    }

    void Fluids::Flood(const BlockPos& at, Kind kind, int depth) {
        const uint16_t there = blocks.Read(at).value_or(BlockRegistry::kAir);
        if (there != BlockRegistry::kAir && table[there].fluid == Kind::None)
            drops.Drop(at, there, {.explosionRadius = 1.0f});
        blocks.Write(at, Block(kind, depth));
    }

    void Fluids::FlowAt(const BlockPos& at) {
        const auto here = blocks.Read(at);
        const Level self = LevelAt(at);
        if (!here || self.kind == Kind::None)
            return;
        const Kind kind = self.kind;
        if (kind == Kind::Lava && Harden(at, self.depth))
            return;
        const bool slow = kind == Kind::Lava && at.dimension != kNether;
        const Flow flow{*this, kind, slow ? 2 : 1, slow ? 2 : 4};
        int depth = self.depth;

        // A flowing block takes its level from its neighbours.
        if (table[*here].fluid != Kind::None && depth != 0) {
            int nearest = 99, sources = 0;
            for (const auto& side : kSides) {
                const Level beside = LevelAt(at.Offset(side));
                if (beside.kind != kind)
                    continue;
                sources += beside.depth == 0;
                nearest = std::min(nearest, beside.depth >= kFalling ? 0 : beside.depth);
            }
            const Level below = LevelAt(at.Down());
            const auto floor = blocks.Read(at.Down());
            const bool rests =
                !floor || BlockSolid(*floor) || (below.kind == Kind::Water && below.depth == 0);
            int next = nearest + flow.loss;
            if (kind == Kind::Water && sources >= 2 && rests) {
                next = 0;
            } else if (LevelAt(at.Up()).kind == kind) {
                next = kFalling;
            } else if (next > 7) {
                blocks.Write(at, BlockRegistry::kAir);
                return;
            }
            if (next != depth)
                blocks.Write(at, Block(kind, next));
            depth = next;
        }
        if (Fall(at, kind) && depth != 0)
            return;
        const int sideways = depth >= kFalling ? flow.loss : depth + flow.loss;
        if (sideways <= 7)
            Spread(at, flow, sideways);
    }

    // True when it goes on below.
    bool Fluids::Fall(const BlockPos& at, Kind kind) {
        const BlockPos down = at.Down();
        const auto block = blocks.Read(down);
        if (!block)
            return false;
        const BlockRules& below = table[*block];
        if (kind == Kind::Lava && below.fluid == Kind::Water) {
            Fizz(down, "minecraft:stone");
            return true;
        }
        if (below.fluid == kind) {
            if (below.fluidDepth != 0 && below.fluidDepth < kFalling)
                blocks.Write(down, Block(kind, kFalling));
            return below.fluidDepth != 0;
        }
        if (below.fluid != Kind::None || !below.Is(BlockRules::Washable))
            return false;
        Flood(down, kind, kFalling);
        return true;
    }

    void Fluids::Spread(const BlockPos& at, Flow flow, int depth) {
        std::array<int, 4> cost{};
        int cheapest = kNoDrop;
        for (int side = 0; side < 4; side++) {
            const BlockPos next = at.Offset(kSides[side]);
            if (!flow.Enters(flow.RulesAt(next))) {
                cost[side] = kClosed;
                continue;
            }
            cost[side] = flow.Enters(flow.RulesAt(next.Down())) ? 0 : flow.Slope(next, 1, side ^ 1);
            cheapest = std::min(cheapest, cost[side]);
        }
        for (int side = 0; side < 4; side++) {
            const BlockPos next = at.Offset(kSides[side]);
            const BlockRules& there = flow.RulesAt(next);
            if (cost[side] != cheapest ||
                (there.fluid == flow.kind && (there.fluidDepth >= kFalling || there.fluidDepth <= depth)))
                continue;
            Flood(next, flow.kind, depth);
        }
    }
}
