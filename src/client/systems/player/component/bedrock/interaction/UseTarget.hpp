#pragma once
#include "client/systems/blocks/BlockUse.hpp"

#include <glm/glm.hpp>
#include <optional>

namespace perlin::interaction {
    // What a click at the aimed spot does.
    struct UseTarget {
        blockuse::Use use = blockuse::Use::Nothing;
        glm::ivec3 cell{};
        // Building has its own rhythm. It says whether the held button places a block now.
        std::optional<bool> buildDue;
        bool insidePlayer = false;
    };
}
