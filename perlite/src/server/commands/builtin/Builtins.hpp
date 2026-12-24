#pragma once
#include "server/commands/CommandRegistry.hpp"

#include <functional>

namespace perlin::server {
    class AccessControl;
    class ActorWorlds;
    class Dimensions;
    class GameRules;
    class LevelBlocks;
    class LocateSearch;
    class PlayerList;
    class PluginHost;
    class Presence;
    class TickRate;
    class Weather;
    class WorldSaver;
    class WorldSpawn;
    struct ServerConfig;
    struct WorldClock;

    void RegisterInfoCommands(CommandRegistry& commands, const ServerConfig& config,
                              const PlayerList& players, const PluginHost& host);
    void RegisterPlayerCommands(CommandRegistry& commands, const CommandScope& scope, ServerConfig& config,
                                AccessControl& access, ActorWorlds& actors, Presence& presence);
    void RegisterAccessCommands(CommandRegistry& commands, ServerConfig& config, AccessControl& access,
                                const PlayerList& players);
    // Time, weather, rules, difficulty and the world spawn.
    void RegisterWorldCommands(CommandRegistry& commands, ServerConfig& config, const PlayerList& players,
                               GameRules& rules, WorldClock& clock, Weather& weather, WorldSpawn& spawn);
    void RegisterBlockCommands(CommandRegistry& commands, Dimensions& dimensions, LevelBlocks& blocks);
    void RegisterLocateCommand(CommandRegistry& commands, const ServerConfig& config, Dimensions& dimensions,
                               const WorldSpawn& spawn, LocateSearch& search);
    void RegisterExecuteCommand(CommandRegistry& commands, const CommandScope& scope, Dimensions& dimensions);
    void RegisterServerCommands(CommandRegistry& commands, ServerConfig& config, TickRate& rate,
                                const WorldClock& clock, const Dimensions& dimensions,
                                const PlayerList& players, const ActorWorlds& actors, WorldSaver& saver,
                                std::function<void()> stop);
    void RegisterEffectCommands(CommandRegistry& commands, const PlayerList& players,
                                const WorldSpawn& spawn);
}
