#pragma once
#include "server/blocks/LevelBlocks.hpp"

namespace perlin::server {
    class ActorWorlds;
    class Buckets;
    class DragonFight;
    class Fire;
    class PlayerList;
    class Portals;
    class Session;
    struct CatalogItem;

    // Items that do something to the block they are used on, other than being placed.
    class ItemOnBlock {
    public:
        ItemOnBlock(LevelBlocks& blocks, Buckets& buckets, Fire& fire, Portals& portals, DragonFight& fight,
                    ActorWorlds& actors, const PlayerList& players);

        bool Use(Session& by, const BlockPos& at, int face, const CatalogItem& item);

    private:
        bool Ignite(Session& by, const BlockPos& at, int face, bool charge);
        bool Hatch(Session& by, const BlockPos& at, int face, const std::string& egg);
        // Water in a cauldron takes the colour off a shulker box.
        bool WashBox(Session& by, const BlockPos& at, const CatalogItem& box);
        bool SetEye(Session& by, const BlockPos& at);
        bool HasEye(const BlockPos& at) const;
        void OpenEndPortal(const BlockPos& frame);

        LevelBlocks& blocks;
        Buckets& buckets;
        Fire& fire;
        Portals& portals;
        DragonFight& fight;
        ActorWorlds& actors;
        const PlayerList& players;
    };
}
