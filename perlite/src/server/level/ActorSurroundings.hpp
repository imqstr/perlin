#pragma once
#include "server/Config.hpp"
#include "world/inventory/Inventory.hpp"
#include "world/level/chunk/ChunkManager.hpp"

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace perlin {
    class ThreadPool;
}

namespace perlin::server {
    class ActorManager;
    class ActorWorlds;
    class BlockDrops;
    class Dimensions;
    class DragonFight;
    class DroppedItems;
    class GameRules;
    class LevelBlocks;
    class PlayerList;
    class PluginEvents;
    class Redstone;
    class Session;
    class Weather;
    struct Mob;
    struct WorldClock;

    // The parts of the server that actors reach.
    struct ActorParts {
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

    // What actors read from their surroundings and do to them.
    class ActorSurroundings {
    public:
        explicit ActorSurroundings(const ActorParts& parts) : parts(parts) {}

        const ServerConfig& Config() const {
            return parts.config;
        }
        ThreadPool& Workers() {
            return parts.workers;
        }
        std::vector<Session*> PlayersIn(int dimension) const;
        Session* FindSession(uint64_t id) const;
        ChunkManager& World(int dimension);
        ChunkManager* LoadedWorld(int dimension) const;
        uint16_t BlockAt(int dimension, int x, int y, int z);
        void SetBlockIn(int dimension, int x, int y, int z, uint16_t block);
        void DropBlockLoot(int dimension, int x, int y, int z, uint16_t block, const std::string& tool,
                           float explosionRadius, Session* by, int fortune = 0, int silkTouch = 0);
        void WindActivate(int dimension, double x, double y, double z);
        int RuleValue(std::string_view name) const;
        uint64_t TickCount() const;
        int64_t DayTime() const;
        bool Raining() const;
        bool Thundering() const;
        bool WetAt(int dimension, double x, double feet, double head, double z) const;
        ActorManager& MobsIn(int dimension);
        DragonFight& Fight() {
            return parts.fight;
        }
        void SpawnItem(const ItemStack& stack, double x, double y, double z, double vx, double vy, double vz,
                       int pickupDelay, int dimension, bool fromFishing = false);
        void SpawnXp(int dimension, double x, double y, double z, int amount);

        bool HookEntityDamage(Mob& mob, float& amount, Session* attacker);
        void HookEntityDeath(Mob& mob, Session* killer);
        bool HookEntitySpawn(const std::string& type, uint64_t id, double x, double y, double z,
                             bool natural);
        bool HookExplosion(double x, double y, double z, float& power, uint64_t source);
        bool HookItemPickup(Session& who, const ItemStack& stack);

    private:
        ActorParts parts;
    };
}
