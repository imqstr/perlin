#pragma once
#include <cstdint>
#include <entt/entity/entity.hpp>

namespace perlin::server::actor {
    struct Impact {
        double t = 0;
        uint64_t player = 0;
        entt::entity body = entt::null;
    };
}
