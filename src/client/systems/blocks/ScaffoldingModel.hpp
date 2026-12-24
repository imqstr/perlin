#pragma once
#include "client/systems/blocks/BlockModels.hpp"

#include <cstdint>
#include <vector>

namespace perlin {
    struct BlockAppearance;
}

namespace perlin::scaffolding {
    // What the quads of Model have in place of a texture.
    enum Texture : uint16_t { kTop, kSide, kBottom };

    int TileOf(uint16_t texture, const BlockAppearance& look);

    // The original's shape: a plate on four legs, held by bars. More bars join the feet of a hanging one.
    const std::vector<ModelQuad>& Model(bool hanging);

    // The same shape with the tiles of the block, for an item.
    std::vector<ModelQuad> ItemModel(const BlockAppearance& look);
}
