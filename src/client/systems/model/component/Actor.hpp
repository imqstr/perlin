#pragma once
#include "client/systems/model/EntityTracker.hpp"

#include <entt/entity/entity.hpp>

namespace perlin::entity {
    // The network index and the snapshot cache borrow stable component addresses.
    struct Actor final : Entity {
        static constexpr bool in_place_delete = true;
        static constexpr std::size_t page_size = 32;
        entt::entity handle = entt::null;
    };
}
