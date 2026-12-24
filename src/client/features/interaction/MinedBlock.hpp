#pragma once
#include "network/java/JavaInventory.hpp"

#include <glm/glm.hpp>

namespace perlin::interaction {
    // The last mined block outlives the mining: holding attack on it again continues without a new start.
    struct MinedBlock {
        bool breaking = false;
        glm::ivec3 at{0, -1, 0};
        java::Slot tool;
        float progress = 0;
        int ticks = 0;

        bool continues(const glm::ivec3& block, const java::Slot& held) const {
            if (block != at) {
                return false;
            }
            if (java::Empty(tool) || java::Empty(held)) {
                return java::Empty(tool) && java::Empty(held);
            }
            return held.id == tool.id && java::SameTag(held, tool) &&
                   (java::Damageable(held.id) || held.damage == tool.damage);
        }
    };
}
