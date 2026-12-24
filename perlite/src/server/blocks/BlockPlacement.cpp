#include "server/blocks/BlockPlacement.hpp"

#include "network/session/Session.hpp"
#include "plugin/PluginEvents.hpp"
#include "server/blocks/ItemOnBlock.hpp"
#include "server/blocks/Rails.hpp"
#include "server/blocks/Support.hpp"
#include "server/player/PlayerList.hpp"
#include "world/actor/BlockShape.hpp"
#include "world/container/Containers.hpp"
#include "world/level/block/BlockCatalog.hpp"
#include "world/level/block/Blocks.hpp"
#include "world/level/block/Waterlog.hpp"
#include "world/level/levelgen/bedrock/BlockTraits.hpp"

#include <algorithm>
#include <array>
#include <string>

namespace perlin::server {
    namespace {
        constexpr int kDown = 0, kUp = 1, kNorth = 2;

        bool Known(uint16_t block) {
            return block != BlockRegistry::kAir &&
                   BlockCatalog::Instance().KnownHash(BlockRegistry::Instance().Hash(block));
        }

        // The half that belongs to a door, tall plant or bed: where it goes and what it is.
        struct OtherHalf {
            BlockPos at;
            uint16_t block;
        };
        std::optional<OtherHalf> OtherHalfOf(const BlockPos& at, uint16_t block, int look) {
            const auto& all = bedrock::Blocks::Get();
            if (all.State(block, "upper_block_bit"))
                return OtherHalf{at.Up(), all.With(block, "upper_block_bit", true)};
            if (all.State(block, "head_piece_bit") && all.State(block, "direction"))
                return OtherHalf{at.Beside(look), all.With(block, "head_piece_bit", true)};
            return std::nullopt;
        }

        void TakeOne(Session& by) {
            if (by.Creative())
                return;
            by.Inventory().TakeHeld(1);
            by.SendHeldSlot();
        }
    }

    BlockPlacement::BlockPlacement(LevelBlocks& blocks, const BlockRuleTable& table, Support& support,
                                   const Rails& rails, ItemOnBlock& itemOnBlock, Containers& containers,
                                   const PlayerList& players, PluginEvents& events)
        : blocks(blocks), table(table), support(support), rails(rails), itemOnBlock(itemOnBlock),
          containers(containers), players(players), events(events) {}

    bool BlockPlacement::Place(Session& by, const BlockPos& clicked, int face, double clickY) {
        const auto there = blocks.Read(clicked);
        BlockPos at = clicked.Beside(face);
        const auto refuse = [&] {
            by.CorrectBlock(clicked.x, clicked.y, clicked.z);
            by.CorrectBlock(at.x, at.y, at.z);
            by.CorrectBlock(at.x, at.y + 1, at.z);
            by.SendHeldSlot();
            return false;
        };
        const auto& catalog = BlockCatalog::Instance();
        const ItemStack& held = by.Inventory().Held();
        const CatalogItem* item = held.Empty() ? nullptr : catalog.ItemById(held.networkId);
        if (by.Dead() || by.Visitor() || by.Spectator() || by.GameMode() == 2 || !there || !item)
            return refuse();
        if (itemOnBlock.Use(by, clicked, face, *item))
            return true;
        const uint16_t block = catalog.PlacementBlockForItem(*item, held.meta);
        if (!Known(block) || *there == BlockRegistry::kAir)
            return refuse();
        if (table[*there].Is(BlockRules::Replaceable) && !waterlog::IsWater(*there))
            at = clicked;
        // The slab that was clicked on its open side, or the one already in the space.
        if (face <= kUp)
            if (const auto whole = DoubledSlab(clicked, block, face == kUp))
                return PlaceSlabHalf(by, clicked, *whole, *item) || refuse();
        const auto space = blocks.Read(at);
        if (!space || !by.InReach(at.x, at.y, at.z))
            return refuse();
        if (!table[*space].Is(BlockRules::Replaceable)) {
            const auto whole = DoubledSlab(at, block, face == kDown || (face != kUp && clickY > 0.5));
            return (whole && PlaceSlabHalf(by, at, *whole, *item)) || refuse();
        }
        const auto form = FormOnFace(block, face);
        return (form && PlaceNew(by, at, *form, {face, clickY, by.Yaw(), by.Pitch()}, *item)) || refuse();
    }

    // The double slab of the slab at a place, when the other half is the free one.
    std::optional<uint16_t> BlockPlacement::DoubledSlab(const BlockPos& at, uint16_t slab, bool top) const {
        const auto& all = bedrock::Blocks::Get();
        std::string name = all.NameOf(slab);
        const auto there = blocks.Read(at);
        if (!name.ends_with("_slab") || !there || !all.SameKind(*there, slab))
            return std::nullopt;
        const std::string* half = all.Text(*there, "minecraft:vertical_half");
        if (!half || *half != (top ? "bottom" : "top"))
            return std::nullopt;
        name.replace(name.rfind("_slab"), std::string::npos, "_double_slab");
        const uint16_t whole = BlockCatalog::Instance().DefaultBlock(name);
        return Known(whole) ? std::optional(whole) : std::nullopt;
    }

    bool BlockPlacement::PlaceSlabHalf(Session& by, const BlockPos& at, uint16_t whole,
                                       const CatalogItem& item) {
        if (!by.InReach(at.x, at.y, at.z) || Occupied(at, whole) || events.BlockPlace(by, at, item.name))
            return false;
        blocks.Write(at, whole);
        TakeOne(by);
        return true;
    }

    // Signs and banners have a wall form, and some blocks do not go on every face.
    std::optional<uint16_t> BlockPlacement::FormOnFace(uint16_t block, int face) const {
        const std::string& name = bedrock::Blocks::Get().NameOf(block);
        if (face >= kNorth) {
            const std::string_view standing = name.ends_with("standing_sign")       ? "standing_sign"
                                              : name == "minecraft:standing_banner" ? "standing_banner"
                                                                                    : "";
            if (standing.empty())
                return block;
            const std::string wall = name.substr(0, name.size() - standing.size()) + "wall" +
                                     std::string(standing.substr(standing.find('_')));
            const uint16_t form = BlockCatalog::Instance().DefaultBlock(wall);
            return Known(form) ? std::optional(form) : std::nullopt;
        }
        if (name == "minecraft:ladder" || (face == kUp && name == "minecraft:vine") ||
            (face == kDown &&
             (name.ends_with("_sign") || name.ends_with("banner") || name.ends_with("torch"))))
            return std::nullopt;
        return block;
    }

    bool BlockPlacement::Occupied(const BlockPos& at, uint16_t block) const {
        return BlockSolid(block) && std::ranges::any_of(players.In(at.dimension), [&](const Session* s) {
                   const double feet = s->Y() - 1.62;
                   return !s->Spectator() && !s->Dead() && s->X() + 0.3 > at.x && s->X() - 0.3 < at.x + 1 &&
                          s->Z() + 0.3 > at.z && s->Z() - 0.3 < at.z + 1 && feet + 1.8 > at.y &&
                          feet < at.y + 1;
               });
    }

    bool BlockPlacement::KeepsWater(const BlockPos& at, uint16_t block) const {
        const uint16_t there = blocks.Read(at).value_or(BlockRegistry::kAir);
        const bool source = waterlog::IsWater(there) && table[there].fluidDepth == 0;
        return waterlog::Holds(block) && (source || waterlog::IsWater(blocks.ReadLiquid(at)));
    }

    bool BlockPlacement::PlaceNew(Session& by, const BlockPos& at, uint16_t base, const PlacementAim& aim,
                                  const CatalogItem& item) {
        const uint16_t block = rails.ShapeFor(at, OrientedState(base, aim));
        if (!Known(block))
            return false;
        // All of it is checked before anything is written. Each half counts as there for the other.
        std::vector<PlannedBlock> planned{{at, block, KeepsWater(at, block)}};
        if (const auto other = OtherHalfOf(at, block, Looking(aim.yaw)))
            planned.push_back({other->at, other->block, KeepsWater(other->at, other->block)});
        const bool fits = std::ranges::all_of(planned, [&](const PlannedBlock& plan) {
            const auto there = blocks.Read(plan.at);
            return there && table[*there].Is(BlockRules::Replaceable) && !Occupied(plan.at, plan.block) &&
                   support.Holds(plan.at, plan.block, planned);
        });
        if (!fits || events.BlockPlace(by, at, item.name)) {
            if (planned.size() > 1)
                by.CorrectBlock(planned[1].at.x, planned[1].at.y, planned[1].at.z);
            return false;
        }
        const ItemStack held = by.Inventory().Held();
        for (const PlannedBlock& plan : planned) {
            blocks.Write(plan.at, plan.block, plan.at == at ? BlockWrite::Placed : BlockWrite::Neighbours);
            if (plan.water)
                blocks.WriteLiquid(plan.at, waterlog::Water());
        }
        containers.Unpack(at, held, aim.face);
        TakeOne(by);
        return true;
    }
}
