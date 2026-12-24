#pragma once
#include "plugin/PluginEvents.hpp"
#include "server/Config.hpp"
#include "server/blocks/BlockDrops.hpp"
#include "server/blocks/LevelBlocks.hpp"
#include "server/blocks/Redstone.hpp"
#include "server/level/ActorWorlds.hpp"
#include "server/level/Dimensions.hpp"
#include "server/level/DroppedItems.hpp"
#include "server/level/GameRules.hpp"
#include "server/level/Weather.hpp"
#include "server/level/WorldClock.hpp"
#include "server/player/PlayerList.hpp"

namespace perlin::server {
    class DragonFight;

    // The parts of the server that actors read and change.
    struct ActorSurroundings {
        const ServerConfig& config;
        const PlayerList& players;
        Dimensions& dimensions;
        LevelBlocks& blocks;
        const GameRules& rules;
        const WorldClock& clock;
        const Weather& weather;
        ActorWorlds& actors;
        DragonFight& fight;
        DroppedItems& items;
        BlockDrops& drops;
        Redstone& redstone;
        PluginEvents& events;
        ThreadPool& workers;
    };
}
