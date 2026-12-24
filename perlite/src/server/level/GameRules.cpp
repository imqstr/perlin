#include "server/level/GameRules.hpp"

#include "network/session/Session.hpp"
#include "server/player/PlayerList.hpp"
#include "util/Strings.hpp"

namespace perlin::server {
    GameRules::GameRules(const PlayerList& players) : players(players) {
        static const Rule defaults[] = {
            {"commandBlockOutput", true, 1},
            {"commandBlocksEnabled", true, 1},
            {"doDaylightCycle", true, 1},
            {"doEntityDrops", true, 1},
            {"doFireTick", true, 1},
            {"doImmediateRespawn", true, 0},
            {"doInsomnia", true, 1},
            {"doLimitedCrafting", true, 0},
            {"doMobLoot", true, 1},
            {"doMobSpawning", true, 1},
            {"doTileDrops", true, 1},
            {"doWeatherCycle", true, 1},
            {"drowningDamage", true, 1},
            {"fallDamage", true, 1},
            {"fireDamage", true, 1},
            {"freezeDamage", true, 1},
            {"functionCommandLimit", false, 10000},
            {"keepInventory", true, 0},
            {"maxCommandChainLength", false, 65535},
            {"mobGriefing", true, 1},
            {"naturalRegeneration", true, 1},
            {"playersSleepingPercentage", false, 100},
            {"projectilesCanBreakBlocks", true, 1},
            {"pvp", true, 1},
            {"randomTickSpeed", false, 1},
            {"recipesUnlock", true, 1},
            {"respawnBlocksExplode", true, 1},
            {"sendCommandFeedback", true, 1},
            {"showBorderEffect", true, 1},
            {"showCoordinates", true, 0},
            {"showDaysPlayed", true, 0},
            {"showDeathMessages", true, 1},
            {"showTags", true, 1},
            {"spawnRadius", false, 10},
            {"tntExplodes", true, 1},
            {"tntExplosionDropDecay", true, 0},
        };
        for (const Rule& rule : defaults)
            rules[str::Lower(rule.display)] = rule;
    }

    int GameRules::Value(std::string_view name) const {
        const Rule* rule = Find(name);
        return rule ? rule->value : 0;
    }

    const GameRules::Rule* GameRules::Find(std::string_view name) const {
        const auto it = rules.find(name);
        return it == rules.end() ? nullptr : &it->second;
    }

    bool GameRules::Set(std::string_view name, int value) {
        const auto it = rules.find(name);
        if (it == rules.end())
            return false;
        Rule& rule = it->second;
        rule.value = rule.boolean ? value != 0 : value;
        for (Session* s : players.InGame())
            s->SendGameRule(it->first, rule.boolean, rule.value);
        return true;
    }

    void GameRules::Restore(std::string_view name, bool boolean, int value) {
        if (const auto it = rules.find(name); it != rules.end() && it->second.boolean == boolean)
            it->second.value = value;
    }
}
