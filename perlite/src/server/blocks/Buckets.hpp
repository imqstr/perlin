#pragma once
#include "server/blocks/BlockRules.hpp"
#include "server/blocks/LevelBlocks.hpp"

#include <string>

namespace perlin::server {
    class ActorWorlds;
    class DroppedItems;
    class Fluids;
    class PlayerList;
    class Session;

    // Buckets take a source block, pour it out and set fish free.
    class Buckets {
    public:
        Buckets(LevelBlocks& blocks, const BlockRuleTable& table, Fluids& fluids, const PlayerList& players,
                ActorWorlds& actors, DroppedItems& items);

        // Takes the source the player looks at.
        bool Fill(Session& by);
        // Pours the held bucket out against the face of a block.
        bool Pour(Session& by, const std::string& bucket, const BlockPos& at, int face);

    private:
        bool Scoop(Session& by, const BlockPos& at);
        void Exchange(Session& by, const char* item);
        void Play(const BlockPos& at, const char* sound) const;

        LevelBlocks& blocks;
        const BlockRuleTable& table;
        Fluids& fluids;
        const PlayerList& players;
        ActorWorlds& actors;
        DroppedItems& items;
    };
}
