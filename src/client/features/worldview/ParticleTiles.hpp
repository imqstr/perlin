#pragma once
#include "client/systems/particle/ParticleSystem.hpp"

#include <cstdint>
#include <glm/glm.hpp>

namespace perlin {
    class BlockRegistry;
    class Level;
    class LevelRenderer;

    namespace worldview {
        // The piece of a block's texture that its particles show. face is -1 for a broken block.
        bool particleTile(const LevelRenderer& levelRenderer, const BlockRegistry& palette,
                          const Level* level, bool bedrock, uint16_t id, glm::ivec3 pos, int face,
                          particle::TileChoice& out);
    }
}
