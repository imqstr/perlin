#pragma once
#include <chrono>
#include <glm/glm.hpp>
#include <optional>

namespace perlin::entity {
    struct DroppedItem {
        struct Sample {
            glm::dvec3 pos;
            std::chrono::steady_clock::time_point at;
        };
        std::optional<Sample> server;
        bool moved = false;
    };
}
