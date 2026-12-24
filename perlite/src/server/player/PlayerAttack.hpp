#pragma once
#include <cstdint>

namespace perlin::server {
    class ActorWorlds;
    class Equipment;
    class GameRules;
    class PlayerDamage;
    class PlayerList;
    class PluginEvents;
    class Redstone;
    class Session;
    class Weather;
    struct ItemStack;

    // A player strikes a mob or another player with the held item.
    class PlayerAttack {
    public:
        PlayerAttack(const GameRules& rules, const Weather& weather, const PlayerList& players,
                     ActorWorlds& actors, Redstone& redstone, PluginEvents& events, PlayerDamage& damage,
                     Equipment& equipment);

        void Strike(Session& who, uint64_t target);

    private:
        float DamageOf(const Session& who, const ItemStack& weapon) const;
        bool TargetIsWet(const Session& who, uint64_t target) const;
        bool HitPlayer(Session& who, Session& victim, float amount, float knockback, int fire);
        bool HitMob(Session& who, uint64_t target, float amount, float knockback, int fire);
        // A mace blow from a fall ends the fall, and may throw the player up again.
        void EndSmash(Session& who, const ItemStack& weapon);

        const GameRules& rules;
        const Weather& weather;
        const PlayerList& players;
        ActorWorlds& actors;
        Redstone& redstone;
        PluginEvents& events;
        PlayerDamage& damage;
        Equipment& equipment;
    };
}
