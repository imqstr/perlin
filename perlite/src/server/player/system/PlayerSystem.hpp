#pragma once
#include "util/Ecs.hpp"

namespace perlin::server {
    class BlockTouches;
    class BlockWorld;
    class GameRules;
    class HeldItemUse;
    class PlayerDamage;
    class PlayerEffects;
    class Weather;
    struct ServerConfig;
    struct WorldClock;
}

namespace perlin::server::player {
    using namespace ecs;

    // What the systems read of the world.
    struct World {
        const ServerConfig& config;
        const GameRules& rules;
        const WorldClock& clock;
        const Weather& weather;
        const BlockWorld& blocks;
        const BlockTouches& touches;
    };

    // What a system asks when a change reaches further than the player's components.
    struct Actions {
        PlayerDamage& damage;
        PlayerEffects& effects;
        HeldItemUse& itemUse;
    };
}
