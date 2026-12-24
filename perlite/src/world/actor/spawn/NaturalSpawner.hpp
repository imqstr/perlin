#pragma once
#include "network/session/Session.hpp"
#include "world/actor/mob/MobDef.hpp"

#include <cstdint>
#include <entt/entity/registry.hpp>
#include <string>
#include <unordered_set>

namespace perlin::server::actor {
    struct SpawnClock {
        int ticks = 0;
        std::unordered_set<uint64_t> populatedChunks;
    };

    // The mobs that appear on their own: around players, and with new land.
    class NaturalSpawner {
    public:
        explicit NaturalSpawner(entt::registry& world) : world(&world) {}

        void spawnAroundPlayers() const;
        void populate(int chunkX, int chunkZ) const;

    private:
        struct Place {
            int x = 0, y = 0, z = 0;
        };
        struct Census {
            int monsters = 0, fish = 0, flyers = 0, animals = 0;
        };

        Census census() const;
        void spawnAround(const Session& player, const Census& census, int players) const;
        void spawnMonsters(int x, int z, int surface) const;
        void pack(const std::string& category, const Place& at, bool newLand) const;
        // Whether another actor already stands in the spot.
        bool crowded(double x, double y, double z) const;
        bool fits(const MobDef& def, double x, double y, double z) const;

        entt::registry* world;
    };
}
