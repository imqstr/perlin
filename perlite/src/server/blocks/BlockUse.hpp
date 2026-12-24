#pragma once
#include "server/blocks/BlockRules.hpp"
#include "server/blocks/LevelBlocks.hpp"

namespace perlin::server {
    class Containers;
    class ContainerWindows;
    class PlayerList;
    class Redstone;
    class Session;
    class SleepCycle;

    // What a click on a block does before the held item is used: beds, levers, doors and windows.
    class BlockUse {
    public:
        BlockUse(LevelBlocks& blocks, const BlockRuleTable& table, Redstone& redstone,
                 ContainerWindows& windows, Containers& containers, const PlayerList& players,
                 SleepCycle& sleep);

        bool Use(Session& by, const BlockPos& at);
        // Wooden doors, trapdoors and gates open by hand, iron ones only by power.
        static const char* OpenSound(uint16_t block, bool open);

    private:
        bool Flip(const Session& by, BlockPos at, uint16_t block);

        LevelBlocks& blocks;
        const BlockRuleTable& table;
        Redstone& redstone;
        ContainerWindows& windows;
        Containers& containers;
        const PlayerList& players;
        SleepCycle& sleep;
    };
}
