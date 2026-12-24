#pragma once
#include "client/systems/entity/EntityRenderer.hpp"
#include "client/systems/blocks/BlockEntities.hpp"
#include "client/systems/gfx/Tessellator.hpp"

#include <vector>

namespace perlin {
    class BlockPalette;
}

namespace perlin::entity {
    void BuildBlockEntityDraws(const std::vector<SpecialBlock>& specials, const BlockEntityStore& store,
                               const BlockPalette& palette, const physics::ShulkerLidRules& shulkerLid,
                               float partialTick, const glm::dvec3& camera,
                               std::vector<BlockEntityDraw>& out);
}
