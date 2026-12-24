#pragma once

namespace perlin::server {
    class ActorWorlds;
    class ContainerWindows;
    class Dimensions;
    class DroppedItems;
    class GameRules;
    class PlayerList;
    class PluginEvents;
    class Session;
    class Weather;

    // What changes for everyone when a player joins, leaves or goes to another dimension.
    class Presence {
    public:
        Presence(const PlayerList& players, Dimensions& dimensions, DroppedItems& items, ActorWorlds& actors,
                 ContainerWindows& windows, const GameRules& rules, const Weather& weather,
                 PluginEvents& events);

        void Join(Session& who);
        void Leave(Session& who);
        // Moves the player to a place, also in another dimension.
        void Move(Session& who, int dimension, double x, double y, double z);

    private:
        void ShowAll(Session& to);

        const PlayerList& players;
        Dimensions& dimensions;
        DroppedItems& items;
        ActorWorlds& actors;
        ContainerWindows& windows;
        const GameRules& rules;
        const Weather& weather;
        PluginEvents& events;
    };
}
