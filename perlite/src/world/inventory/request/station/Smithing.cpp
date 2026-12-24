#include "world/crafting/Recipes.hpp"
#include "world/inventory/request/Actions.hpp"

namespace perlin::server::stackrequest {
    // The template, the piece and the material. The piece keeps everything that it had.
    bool Smith(StackWork& work, const CraftRecipe& recipe) {
        const ItemStack& piece = work.inventory.craft[51];
        const ItemStack& material = work.inventory.craft[52];
        const ItemStack& pattern = work.inventory.craft[53];
        if (work.times != 1 || recipe.input.size() != 3 || !Matches(recipe.input[0], pattern) ||
            !Matches(recipe.input[1], piece) || !Matches(recipe.input[2], material) ||
            !work.Require(Slot::SmithingTableTemplate, 53, 1) ||
            !work.Require(Slot::SmithingTableInput, 51, 1) ||
            !work.Require(Slot::SmithingTableMaterial, 52, 1))
            return false;
        ItemStack made = piece;
        if (!recipe.trim) {
            made.networkId = recipe.outputId;
        } else if (!TrimOf(ItemNameOf(pattern.networkId), ItemNameOf(material.networkId), made.trimPattern,
                           made.trimMaterial) ||
                   (made.trimPattern == piece.trimPattern && made.trimMaterial == piece.trimMaterial)) {
            return false;
        }
        work.Offer(std::move(made));
        return true;
    }
}
