#pragma once
#include "server/player/DamageCause.hpp"

#include <string>

namespace perlin::server {
    class Equipment;
    class GameRules;
    class PlayerDeath;
    class PlayerEffects;
    class PlayerList;
    class PluginEvents;
    class Session;
    struct ItemStack;
    struct ServerConfig;

    // Hurts players, after their shield, armour and effects have taken their share.
    class PlayerDamage {
    public:
        struct Blow {
            std::string source{}; // the name of what struck
            Session* attacker = nullptr;
            float knockback = 0.4f;
            bool piercesShield = false;
        };

        PlayerDamage(const ServerConfig& config, const GameRules& rules, const PlayerList& players,
                     PluginEvents& events, PlayerEffects& effects, Equipment& equipment, PlayerDeath& death);

        // `fromX` and `fromZ` are where it comes from. False when the player was not hurt.
        bool Deal(Session& who, float amount, DamageCause cause, double fromX, double fromZ,
                  const Blow& blow);
        bool Deal(Session& who, float amount, DamageCause cause, double fromX, double fromZ) {
            return Deal(who, amount, cause, fromX, fromZ, Blow());
        }
        void SetHealth(Session& who, float value);

    private:
        bool Allowed(const Session& who, DamageCause cause) const;
        // The shield that is held against something from there, or null.
        ItemStack* ShieldAgainst(Session& who, double fromX, double fromZ) const;
        float AfterArmor(Session& who, float amount, DamageCause cause, const Session* attacker);
        bool UseTotem(Session& who);

        const ServerConfig& config;
        const GameRules& rules;
        const PlayerList& players;
        PluginEvents& events;
        PlayerEffects& effects;
        Equipment& equipment;
        PlayerDeath& death;
    };
}
