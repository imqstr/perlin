#pragma once
#include "network/session/Session.hpp"

#include <entt/entity/registry.hpp>

namespace perlin::server::actor {
    // How arrows and tridents leave the world.
    class Retrieval {
    public:
        explicit Retrieval(entt::registry& world) : world(&world) {}

        // Puts it into the player's inventory; false when it does not fit or a plugin forbids it.
        bool collect(entt::entity projectile, Session& player) const;
        // Gone after its time; a trident stays behind as an item.
        void expire(entt::entity projectile) const;

    private:
        entt::registry* world;
    };
}
