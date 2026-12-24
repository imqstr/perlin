#pragma once
#include "world/level/BlockPos.hpp"

#include <cstdint>
#include <random>
#include <string>

namespace perlin::server {
    class ActorWorlds;
    class Containers;
    class DroppedItems;
    class LevelBlocks;
    class Session;
    struct ServerConfig;

    struct BreakTool {
        std::string item;
        float explosionRadius = 0.0f;
        Session* by = nullptr;
        int fortune = 0, silkTouch = 0;
    };

    // What a broken block leaves behind.
    class BlockDrops {
    public:
        BlockDrops(const ServerConfig& config, const LevelBlocks& blocks, DroppedItems& items,
                   ActorWorlds& actors, Containers& containers);

        void Drop(const BlockPos& at, uint16_t block, const BreakTool& tool = {});

    private:
        const ServerConfig& config;
        const LevelBlocks& blocks;
        DroppedItems& items;
        ActorWorlds& actors;
        Containers& containers;
        std::mt19937 rng{std::random_device{}()};
    };
}
