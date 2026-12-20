#pragma once

#include <glm/glm.hpp>
#include <optional>

namespace perlin {
    class BlockPalette;
    class Level;

    namespace worldview {
        struct SleepingBed {
            glm::ivec3 head;
            int direction;
            bool straw;
        };

        std::optional<SleepingBed> FindSleepingBed(BlockPalette& palette, const Level& level, glm::dvec3 feet,
                                                   std::optional<glm::ivec3> reported, bool native);
    }
}
