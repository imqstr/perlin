#pragma once
#include "server/blocks/LevelBlocks.hpp"

namespace perlin::server {
    class ActorManager;

    // Sand, gravel and the like start to fall in the overworld.
    class Gravity {
    public:
        Gravity(LevelBlocks& blocks, ActorManager& overworld) : blocks(blocks), actors(overworld) {}

        void OnBlockChanged(const BlockChange& change);
        void Tick();

    private:
        LevelBlocks& blocks;
        ActorManager& actors;
    };
}
