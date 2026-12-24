#include "server/blocks/Support.hpp"

#include "network/session/Session.hpp"
#include "server/blocks/BlockDrops.hpp"
#include "server/blocks/Rails.hpp"
#include "server/level/GameRules.hpp"
#include "server/player/PlayerList.hpp"
#include "world/level/block/Waterlog.hpp"
#include "world/level/levelgen/bedrock/BlockTraits.hpp"

#include <algorithm>
#include <string>
#include <utility>

namespace perlin::server {
    namespace {
        using bedrock::Blocks;
        using bedrock::IVec3;
        using Footing = BlockRules::Footing;

        // Water in the liquid layer shows as a flooded block.
        class PlannedView final : public bedrock::BlockView {
        public:
            PlannedView(const BlockWorld& blocks, int dimension, std::span<const PlannedBlock> planned)
                : blocks(blocks), dimension(dimension), planned(planned) {}

            bedrock::BlockId Get(const IVec3& p) const override {
                const BlockPos at{dimension, p.x, p.y, p.z};
                for (const PlannedBlock& plan : planned)
                    if (plan.at == at)
                        return plan.water ? Blocks::Get().Flooded(plan.block) : plan.block;
                const uint16_t block = blocks.Read(at).value_or(bedrock::kAirId);
                if (block >= bedrock::kFloodedBit)
                    return bedrock::kAirId;
                return waterlog::IsWater(blocks.ReadLiquid(at)) ? Blocks::Get().Flooded(block) : block;
            }

        private:
            const BlockWorld& blocks;
            int dimension;
            std::span<const PlannedBlock> planned;
        };

        // The block a torch leans on; below it for one that stands.
        IVec3 TorchSide(const std::string& facing) {
            if (facing == "north")
                return {0, 0, -1};
            if (facing == "south")
                return {0, 0, 1};
            if (facing == "west")
                return {-1, 0, 0};
            if (facing == "east")
                return {1, 0, 0};
            return {0, -1, 0};
        }
    }

    Support::Support(LevelBlocks& blocks, const BlockRuleTable& table, const GameRules& rules,
                     BlockDrops& drops, const PlayerList& players)
        : blocks(blocks), table(table), rules(rules), drops(drops), players(players) {}

    void Support::OnBlockChanged(const BlockChange& change) {
        if (queue.size() >= 65536)
            return;
        queue.push_back(change.at);
        for (int face = 0; face < 6; face++)
            queue.push_back(change.at.Beside(face));
    }

    bool Support::Holds(const BlockPos& at, uint16_t block, std::span<const PlannedBlock> planned) const {
        if (block == BlockRegistry::kAir || block >= bedrock::kFloodedBit)
            return true;
        const Blocks& b = Blocks::Get();
        const bedrock::BlockEntry& entry = b.Entry(block);
        if (entry.liquid)
            return true;
        const PlannedView view(blocks, at.dimension, planned);
        const IVec3 pos{at.x, at.y, at.z};
        const bedrock::BlockId below = view.Get(pos.Down());
        if (entry.upper == 1)
            return b.SameKind(below, block);
        if (entry.support != bedrock::Support::Anywhere && !bedrock::CanSurvive(view, view.Get(pos), pos))
            return false;
        const auto behind = [&] {
            const auto& offset = kFaceOffsets[static_cast<size_t>(
                std::clamp(b.Int(block, "facing_direction").value_or(1), 0, 5))];
            return b.Entry(view.Get(pos - IVec3{offset[0], offset[1], offset[2]}));
        };
        const bool floor = b.Entry(below).topCentre;
        switch (table[block].footing) {
        case Footing::Anywhere:
            return true;
        case Footing::Clinging: {
            bedrock::Shapes shapes;
            shapes.water = waterlog::Water();
            shapes.doublePlantsKeepOrphans = false;
            return shapes.UpdateFromNeighbours(view, pos) == view.Get(pos);
        }
        case Footing::Torch: {
            const IVec3 side = TorchSide(*b.Text(block, "torch_facing_direction"));
            return side.y < 0 ? floor : b.Entry(view.Get(pos + side)).full;
        }
        case Footing::Hanging:
            return behind().full;
        case Footing::Button:
            return behind().topCentre;
        case Footing::Farmland:
            return b.NameIs(below, "minecraft:farmland");
        case Footing::Carpet:
            return !b.IsAir(below);
        case Footing::Rail: {
            const auto slope = Rails::SlopeSupport(block);
            return floor && (!slope ||
                             b.Entry(view.Get(pos + IVec3{(*slope)[0], (*slope)[1], (*slope)[2]})).topCentre);
        }
        case Footing::Floor:
            return floor;
        case Footing::Wart:
            return b.NameIs(below, "minecraft:soul_sand");
        case Footing::Lantern:
            return !b.IsAir(b.Flag(block, "hanging") ? view.Get(pos.Up()) : below);
        }
        return true;
    }

    void Support::Tick() {
        std::vector<BlockPos> due = std::exchange(queue, {});
        std::ranges::sort(due);
        due.erase(std::ranges::unique(due).begin(), due.end());
        for (const BlockPos& at : due) {
            const auto block = blocks.Read(at);
            if (!block || Holds(at, *block))
                continue;
            if (rules.Value("dotiledrops"))
                drops.Drop(at, *block);
            blocks.Write(at, BlockRegistry::kAir);
            const int32_t hash = BlockRegistry::Instance().Hash(*block);
            for (Session* s : players.In(at.dimension))
                s->SendLevelEvent(2001, at.x + 0.5, at.y + 0.5, at.z + 0.5, hash);
            BreakOtherHalf(at, *block);
        }
    }

    void Support::BreakOtherHalf(const BlockPos& at, uint16_t broken) {
        const Blocks& b = Blocks::Get();
        BlockPos other = at;
        if (b.State(broken, "upper_block_bit")) {
            other = b.Flag(broken, "upper_block_bit") ? at.Down() : at.Up();
        } else if (const auto direction = b.Int(broken, "direction");
                   direction && b.State(broken, "head_piece_bit")) {
            constexpr int kToHead[4] = {3, 4, 2, 5}; // the faces south, west, north and east
            other = at.Offset(kFaceOffsets[static_cast<size_t>(kToHead[*direction & 3])],
                              b.Flag(broken, "head_piece_bit") ? -1 : 1);
        } else {
            return;
        }
        if (const auto half = blocks.Read(other);
            half && *half != BlockRegistry::kAir && b.SameKind(*half, broken))
            blocks.Write(other, BlockRegistry::kAir);
    }
}
