#pragma once
#include "world/actor/component/Position.hpp"
#include "world/actor/component/Velocity.hpp"
#include "world/actor/mob/MobDef.hpp"
#include "world/actor/projectile/Flight.hpp"
#include "world/inventory/Inventory.hpp"

#include <cstdint>
#include <entt/entity/handle.hpp>
#include <entt/entity/registry.hpp>
#include <string>

namespace perlin::server::actor {
    // What a plugin decides about a mob that it spawns.
    struct SpawnLook {
        float yaw = 0, pitch = 0;
        bool baby = false;
        std::string name;
    };

    // Brings actors into the dimension and takes them out of it.
    class Spawner {
    public:
        explicit Spawner(entt::registry& world) : world(&world) {}

        // An invalid handle when there is no such mob or a plugin forbids it.
        entt::handle mob(const std::string& identifier, double x, double y, double z, bool persistent = true,
                         const SpawnLook* look = nullptr) const;
        entt::handle dragon(double x, double y, double z) const;
        entt::handle crystal(double x, double y, double z, bool showBase) const;
        entt::handle fallingBlock(double x, double y, double z, uint16_t block) const;
        entt::handle tnt(double x, double y, double z, int fuse) const;
        // Flies from (x, y, z) at the given velocity in blocks per tick.
        entt::handle projectile(ProjectileType type, double x, double y, double z, double vx, double vy,
                                double vz, uint64_t shooter, bool recoverable = true,
                                const ItemStack* ammunition = nullptr) const;
        void experience(double x, double y, double z, int amount) const;
        entt::handle item(uint64_t id, const ItemStack& stack, const Position& position,
                          const Velocity& velocity, int pickupDelay, bool fromFishing) const;

        // Puts back an actor from a save under its own id.
        entt::handle restore(uint64_t id, const MobDef& def, const Position& position) const;
        void resize(entt::entity mob, int sizeClass) const;
        void remove(entt::entity actor) const;

    private:
        entt::handle place(uint64_t id, const MobDef& def, const Position& position) const;
        uint64_t newId() const;

        entt::registry* world;
    };
}
