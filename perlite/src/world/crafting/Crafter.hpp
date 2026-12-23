#pragma once
#include "world/crafting/Recipes.hpp"
#include "world/inventory/Inventory.hpp"
#include <array>
#include <optional>
#include <span>

namespace perlin::server {
    struct CrafterMatch {
        const CraftRecipe* recipe = nullptr;
        std::array<int, 9> consume{};
    };
    // Select one complete crafting-table recipe from a physical 3x3 grid.
    // No mutation, so a rejected recipe cannot consume or duplicate items.
    std::optional<CrafterMatch> MatchCrafter(std::span<const ItemStack> grid);
}
