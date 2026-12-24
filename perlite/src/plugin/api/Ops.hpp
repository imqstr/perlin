#pragma once
#include "plugin/ApiTypes.hpp"
#include "plugin/PluginApi.hpp"

namespace perlin::mods {
    class PluginAsync;
}

namespace perlin::server {
    class AccessControl;
    class ActorWorlds;
    class CommandRegistry;
    class Console;
    class ContainerWindows;
    class Containers;
    class ContentRegistry;
    class Dimensions;
    class DroppedItems;
    class GameRules;
    class LevelBlocks;
    class PlayerList;
    class PluginEvents;
    class PluginRecipes;
    class Presence;
    class TickRate;
    class Weather;
    class WorldSaver;
    class WorldSpawn;
    struct ServerConfig;
    struct WorldClock;
}

// What plugins can ask the server for, one file per topic.
namespace perlin::server::api {
    using Ops = abi::host::OpTable<PluginCall>;

    void AddActorOps(Ops& ops, ActorWorlds& actors, const PlayerList& players, const Dimensions& dimensions);
    void AddBlockOps(Ops& ops, Dimensions& dimensions, LevelBlocks& blocks);
    void AddCommandOps(Ops& ops, CommandRegistry& commands, Console& console, const PlayerList& players);
    void AddContentOps(Ops& ops, ContentRegistry& content, Dimensions& dimensions, const WorldSaver& saver);
    void AddEntityOps(Ops& ops, ActorWorlds& actors, const PlayerList& players);
    void AddItemOps(Ops& ops, const PlayerList& players, const Dimensions& dimensions, DroppedItems& items);
    void AddJobOps(Ops& ops, mods::PluginAsync& jobs);
    void AddMachineOps(Ops& ops, const ContentRegistry& content, const LevelBlocks& blocks,
                       Containers& containers, ContainerWindows& windows);
    void AddMessageOps(Ops& ops, const PlayerList& players, const Dimensions& dimensions,
                       PluginEvents& events);
    void AddPlayerOps(Ops& ops, const PlayerList& players, const Dimensions& dimensions, Presence& presence,
                      AccessControl& access);
    void AddRecipeOps(Ops& ops, PluginRecipes& recipes, const PlayerList& players);
    void AddWorldOps(Ops& ops, ServerConfig& config, const PlayerList& players, Dimensions& dimensions,
                     GameRules& rules, WorldClock& clock, Weather& weather, WorldSpawn& spawn,
                     const TickRate& rate);
}
