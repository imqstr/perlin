#pragma once
#include "server/blocks/BlockWorld.hpp"

#include <string>

namespace perlin::server {
    class BlockBreaking;
    class BlockTouches;
    class PlayerList;
    class Session;

    // The cracks in a block while a player digs, and the end of it.
    class BlockDigging {
    public:
        BlockDigging(const BlockWorld& blocks, const BlockTouches& touches, const PlayerList& players,
                     BlockBreaking& breaking);

        void Start(Session& who, const BlockPos& at);
        // The player still digs there: bits fly off the face that is hit.
        void Continue(Session& who, const BlockPos& at, int face);
        void Stop(Session& who);
        void Finish(Session& who, const BlockPos& at);
        // Follows a change of the tool, the effects or the block.
        void Update(Session& who);

    private:
        double ProgressPerTick(const Session& who, const std::string& block) const;
        void ShowCracks(int event, const BlockPos& at, int data) const;

        const BlockWorld& blocks;
        const BlockTouches& touches;
        const PlayerList& players;
        BlockBreaking& breaking;
    };
}
