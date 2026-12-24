#pragma once
#include "server/blocks/BlockWorld.hpp"

#include <random>
#include <string>

namespace perlin::server {
    class DroppedItems;
    class PlayerEffects;
    class PlayerList;
    class PluginEvents;
    class RangedUse;
    class Session;

    // Items that are used over time: food, drinks, and the weapons that are drawn first.
    class HeldItemUse {
    public:
        HeldItemUse(const BlockWorld& blocks, const PlayerList& players, DroppedItems& items,
                    PluginEvents& events, PlayerEffects& effects, RangedUse& ranged);

        void Start(Session& who);
        void Tick(Session& who);
        // The button came up. `consumed` says that the client has eaten it all.
        void Release(Session& who, bool consumed);

    private:
        void Finish(Session& who);
        void Digest(Session& who, const std::string& food, uint16_t potion);
        void TeleportNearby(Session& who);
        void LeaveRest(Session& who, const char* item);

        const BlockWorld& blocks;
        const PlayerList& players;
        DroppedItems& items;
        PluginEvents& events;
        PlayerEffects& effects;
        RangedUse& ranged;
        std::mt19937 rng{std::random_device{}()};
    };
}
