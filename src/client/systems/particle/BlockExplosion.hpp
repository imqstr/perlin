#pragma once
#include <glm/glm.hpp>
#include <vector>

namespace perlin::particle {
    // The blocks one explosion removed, as the server lists them for their smoke.
    struct BlockExplosion {
        glm::dvec3 origin{0.0};
        float radius = 0;
        std::vector<glm::dvec3> blocks;
    };

    // Smoke starts at a random point of the block and a puff halfway to the centre. Both are
    // pushed away from the explosion, harder when the block was close to it.
    struct ExplosionPuff {
        glm::dvec3 smoke, puff, velocity;
    };

    // `random` returns uniform values in [0, 1).
    template <class Random>
    ExplosionPuff MakeExplosionPuff(const BlockExplosion& explosion, const glm::dvec3& block,
                                    Random&& random) {
        const glm::dvec3 at = block + glm::dvec3{random(), random(), random()};
        const glm::dvec3 away = at - explosion.origin;
        const double push = (random() * random() + 0.3) * static_cast<double>(explosion.radius) /
                            (2.0 * glm::dot(away, away) + 0.1);
        return {at, (at + explosion.origin) * 0.5, away * push};
    }
}
