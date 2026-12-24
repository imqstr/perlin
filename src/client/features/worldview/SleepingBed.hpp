#pragma once

#include <glm/glm.hpp>
#include <optional>

namespace perlin {
    class BlockRegistry;
    class Level;
    namespace entity {
        struct Entity;
    }

    namespace worldview {
        struct SleepingBed {
            glm::ivec3 head;
            int direction;
            bool straw;
        };

        std::optional<SleepingBed> FindSleepingBed(BlockRegistry& palette, const Level& level,
                                                   glm::dvec3 feet, std::optional<glm::ivec3> reported,
                                                   bool native);
        void layInBed(BlockRegistry& palette, const Level& level, entity::Entity& sleeper,
                      bool bedrockAnimations);
    }
}
