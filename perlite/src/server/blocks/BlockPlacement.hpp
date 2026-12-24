#pragma once
#include "server/blocks/BlockRules.hpp"
#include "server/blocks/LevelBlocks.hpp"
#include "world/level/block/PlacementState.hpp"

#include <optional>

namespace perlin::server {
    class Containers;
    class ItemOnBlock;
    class PlayerList;
    class PluginEvents;
    class Rails;
    class Session;
    class Support;
    struct CatalogItem;

    // Places the held block the way the client predicts it: doors, beds and tall plants take two
    // blocks, a slab joins its other half, and a block that can hold water keeps it.
    class BlockPlacement {
    public:
        BlockPlacement(LevelBlocks& blocks, const BlockRuleTable& table, Support& support, const Rails& rails,
                       ItemOnBlock& itemOnBlock, Containers& containers, const PlayerList& players,
                       PluginEvents& events);

        bool Place(Session& by, const BlockPos& clicked, int face, double clickY);

    private:
        // Nothing when the block cannot go there.
        std::optional<uint16_t> DoubledSlab(const BlockPos& at, uint16_t slab, bool top) const;
        std::optional<uint16_t> FormOnFace(uint16_t block, int face) const;
        bool PlaceSlabHalf(Session& by, const BlockPos& at, uint16_t whole, const CatalogItem& item);
        bool PlaceNew(Session& by, const BlockPos& at, uint16_t block, const PlacementAim& aim,
                      const CatalogItem& item);
        bool Occupied(const BlockPos& at, uint16_t block) const;
        bool KeepsWater(const BlockPos& at, uint16_t block) const;

        LevelBlocks& blocks;
        const BlockRuleTable& table;
        Support& support;
        const Rails& rails;
        ItemOnBlock& itemOnBlock;
        Containers& containers;
        const PlayerList& players;
        PluginEvents& events;
    };
}
