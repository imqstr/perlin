#pragma once
#include "world/actor/component/ImpactDamage.hpp"
#include "world/actor/component/Position.hpp"
#include "world/actor/component/Velocity.hpp"

#include <algorithm>
#include <cmath>

namespace perlin::server::actor {
    // Where a projectile meets something, and the way it flew there.
    struct HitPoint {
        double x = 0, y = 0, z = 0;
        double fromX = 0, fromZ = 0; // a point just behind it: what it hits is pushed away from there
        double length = 0, flat = 0;
    };

    inline HitPoint hitPoint(const Position& position, const Velocity& way, double t) {
        HitPoint hit{position.x + way.x * t, position.y + way.y * t, position.z + way.z * t};
        hit.flat = std::max(1e-6, std::sqrt(way.x * way.x + way.z * way.z));
        hit.length = std::sqrt(way.x * way.x + way.y * way.y + way.z * way.z);
        hit.fromX = hit.x - way.x / hit.flat;
        hit.fromZ = hit.z - way.z / hit.flat;
        return hit;
    }

    inline float flightDamage(const ImpactDamage& damage, double length) {
        return damage.fixed > 0
                   ? damage.fixed
                   : static_cast<float>(std::ceil(std::clamp(length * damage.perSpeed, 0.0, 2147483647.0)));
    }
}
