#pragma once
#include "world/actor/component/Beam.hpp"

#include <cstdint>
#include <optional>
#include <string>

namespace perlin::server::actor {
    // Everything about an actor that travels in its metadata.
    struct ActorLook {
        uint64_t flags = 0;
        int64_t target = 0, owner = 0;
        float scale = 1, width = 0, height = 0;
        std::optional<int> variant, color, potion;
        std::optional<Beam> beam;
        std::string name;

        bool operator==(const ActorLook&) const = default;
    };
}
