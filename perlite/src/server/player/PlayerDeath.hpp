#pragma once
#include "server/player/DamageCause.hpp"

#include <random>
#include <string>

namespace perlin::server {
    class ActorWorlds;
    class BlockDigging;
    class ContainerWindows;
    class DroppedItems;
    class GameRules;
    class PlayerEffects;
    class PlayerList;
    class PluginEvents;
    class Presence;
    class Session;
    class WorldSpawn;
    struct ServerConfig;

    // The end of a player: what they leave behind, what everyone reads, and the way back.
    class PlayerDeath {
    public:
        PlayerDeath(const ServerConfig& config, const GameRules& rules, PlayerList& players,
                    PluginEvents& events, ContainerWindows& windows, DroppedItems& items, ActorWorlds& actors,
                    const WorldSpawn& spawn, PlayerEffects& effects, BlockDigging& digging,
                    Presence& presence);

        void Die(Session& who, DamageCause cause, const std::string& source);
        void Respawn(Session& who);

    private:
        void DropEverything(Session& who);

        const ServerConfig& config;
        const GameRules& rules;
        PlayerList& players;
        PluginEvents& events;
        ContainerWindows& windows;
        DroppedItems& items;
        ActorWorlds& actors;
        const WorldSpawn& spawn;
        PlayerEffects& effects;
        BlockDigging& digging;
        Presence& presence;
        std::mt19937 rng{std::random_device{}()};
    };
}
