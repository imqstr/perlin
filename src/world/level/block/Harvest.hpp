#pragma once
#include "world/item/ItemDefinition.hpp"

#include <string_view>

namespace perlin::blocks {
    struct Harvest {
        float hardness = 1.5f;
        items::ToolKind tool = items::ToolKind::None;
        // The pickaxe tier the block needs to drop something, from 1 (wood) to 4 (diamond).
        int level = 0;
    };

    // Reads block_destroy.tsv. Only the first call does.
    void LoadHarvest(std::string_view table);
    // Null for a block the table does not list.
    const Harvest* FindHarvest(std::string_view block);
}
