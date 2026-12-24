#pragma once
#include "network/session/Session.hpp"

#include <cstdint>
#include <entt/entity/registry.hpp>

namespace perlin::server::actor {
    // What a potion does to whoever it touches; the scales weaken it with distance.
    struct PotionTouch {
        int meta = 0;
        double durationScale = 1, instantScale = 1;
        double x = 0, z = 0;
    };

    class Potions {
    public:
        explicit Potions(entt::registry& world) : world(&world) {}

        bool touch(Session& player, const PotionTouch& potion, uint64_t shooter) const;
        bool touch(entt::entity mob, const PotionTouch& potion, Session* shooter) const;

    private:
        entt::registry* world;
    };
}
