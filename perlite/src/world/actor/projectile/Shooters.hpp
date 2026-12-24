#pragma once
#include "network/session/Session.hpp"
#include "world/actor/component/Shooter.hpp"

#include <cstdint>
#include <entt/entity/registry.hpp>
#include <string>

namespace perlin::server::actor {
    // Who is behind a projectile that hits something.
    struct Attribution {
        Session* player = nullptr;
        uint64_t id = 0;
        bool fromPlayer = false;
        std::string name;
    };

    class Shooters {
    public:
        explicit Shooters(entt::registry& world) : world(&world) {}

        Attribution of(const Shooter& shooter) const;
        // Whether the rules of the world let the shooter harm this player.
        bool mayHarm(const Attribution& shooter, const Session& player) const;

    private:
        const entt::registry* world;
    };
}
