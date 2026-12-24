#include "server/level/ActorSurroundings.hpp"

#include "plugin/PluginEvents.hpp"
#include "server/blocks/BlockDrops.hpp"
#include "server/blocks/LevelBlocks.hpp"
#include "server/blocks/Redstone.hpp"
#include "server/level/ActorWorlds.hpp"
#include "server/level/Dimensions.hpp"
#include "server/level/DroppedItems.hpp"
#include "server/level/GameRules.hpp"
#include "server/level/Weather.hpp"
#include "server/level/WorldClock.hpp"
#include "server/player/PlayerList.hpp"

namespace perlin::server {
    std::vector<Session*> ActorSurroundings::PlayersIn(int dimension) const {
        return parts.players.In(dimension);
    }
    Session* ActorSurroundings::FindSession(uint64_t id) const {
        return parts.players.Find(id);
    }
    ChunkManager& ActorSurroundings::World(int dimension) {
        return parts.dimensions.World(dimension);
    }
    ChunkManager* ActorSurroundings::LoadedWorld(int dimension) const {
        return parts.dimensions.Loaded(dimension);
    }
    uint16_t ActorSurroundings::BlockAt(int dimension, int x, int y, int z) {
        return parts.dimensions.BlockAt({dimension, x, y, z});
    }
    void ActorSurroundings::SetBlockIn(int dimension, int x, int y, int z, uint16_t block) {
        parts.blocks.Write({dimension, x, y, z}, block);
    }
    void ActorSurroundings::DropBlockLoot(int dimension, int x, int y, int z, uint16_t block,
                                          const std::string& tool, float explosionRadius, Session* by,
                                          int fortune, int silkTouch) {
        parts.drops.Drop({dimension, x, y, z}, block, {tool, explosionRadius, by, fortune, silkTouch});
    }
    void ActorSurroundings::WindActivate(int dimension, double x, double y, double z) {
        parts.redstone.Blow(dimension, x, y, z);
    }
    int ActorSurroundings::RuleValue(std::string_view name) const {
        return parts.rules.Value(name);
    }
    uint64_t ActorSurroundings::TickCount() const {
        return parts.clock.tick;
    }
    int64_t ActorSurroundings::DayTime() const {
        return parts.clock.dayTime;
    }
    bool ActorSurroundings::Raining() const {
        return parts.weather.Raining();
    }
    bool ActorSurroundings::Thundering() const {
        return parts.weather.Thundering();
    }
    bool ActorSurroundings::WetAt(int dimension, double x, double feet, double head, double z) const {
        return parts.weather.WetAt(dimension, x, feet, head, z);
    }
    ActorManager& ActorSurroundings::MobsIn(int dimension) {
        return parts.actors.In(dimension);
    }
    void ActorSurroundings::SpawnItem(const ItemStack& stack, double x, double y, double z, double vx,
                                      double vy, double vz, int pickupDelay, int dimension,
                                      bool fromFishing) {
        parts.items.Spawn(stack, {dimension, x, y, z, vx, vy, vz}, pickupDelay, fromFishing);
    }

    bool ActorSurroundings::HookEntityDamage(uint64_t id, const char* type, float& amount,
                                             Session* attacker) {
        return parts.events.EntityDamage(id, type, amount, attacker);
    }
    void ActorSurroundings::HookEntityDeath(uint64_t id, const char* type, double x, double y, double z,
                                            Session* killer) {
        parts.events.EntityDeath(id, type, x, y, z, killer);
    }
    bool ActorSurroundings::HookEntitySpawn(const std::string& type, uint64_t id, double x, double y,
                                            double z, bool natural) {
        return parts.events.EntitySpawn(type, id, x, y, z, natural);
    }
    bool ActorSurroundings::HookExplosion(double x, double y, double z, float& power, uint64_t source) {
        return parts.events.Explosion(x, y, z, power, source);
    }
    bool ActorSurroundings::HookItemPickup(Session& who, const ItemStack& stack) {
        return parts.events.ItemPickup(who, stack);
    }
}
