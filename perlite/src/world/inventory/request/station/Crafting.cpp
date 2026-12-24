#include "world/container/ContainerKind.hpp"
#include "world/crafting/Recipes.hpp"
#include "world/inventory/request/Actions.hpp"

#include <algorithm>
#include <optional>
#include <string_view>

namespace perlin::server::stackrequest {
    namespace {
        struct Station {
            std::string_view block;
            int kind;
            Slot result;
        };
        constexpr Station kStations[]{
            {"smithing_table", container::SmithingTable, Slot::SmithingTableResult},
            {"stonecutter", container::Stonecutter, Slot::StonecutterResult},
            {"cartography_table", container::Cartography, Slot::CartographyResult},
        };

        // Where the recipe is made: the slot of its result, or nothing when that station is not open.
        std::optional<Slot> ResultSlot(const CraftRecipe& recipe, int openKind) {
            const auto* station = std::ranges::find(kStations, recipe.block, &Station::block);
            if (station != std::end(kStations))
                return station->kind == openKind ? std::optional(station->result) : std::nullopt;
            if (recipe.block != "crafting_table" || openKind == container::Workbench)
                return Slot::CraftingOutput;
            const bool fitsPlayerGrid =
                recipe.shaped ? recipe.width <= 2 && recipe.height <= 2 : recipe.input.size() <= 4;
            return openKind == container::None && fitsPlayerGrid ? std::optional(Slot::CraftingOutput)
                                                                 : std::nullopt;
        }
    }

    bool Craft(StackWork& work, const Action& action) {
        auto& inventory = work.inventory;
        const CraftRecipe* recipe = Recipes::Instance().ByNetId(action.recipeNetworkId);
        const auto slot = recipe ? ResultSlot(*recipe, inventory.containerKind) : std::nullopt;
        if (!slot || !work.OpenResult(*slot))
            return false;
        work.recipe = recipe;
        work.automatic = action.typeId == proto::ItemStackRequestActionsEntryTypeId::CraftRecipeAuto;
        work.times = std::max<int>(1, action.timesCrafted);
        work.gridBefore = inventory.craft;
        if (work.times > (recipe->dyesBox ? 1 : 64))
            return false;
        if (recipe->smithing)
            return Smith(work, *recipe);
        const int total = recipe->outputCount * work.times;
        if (total <= 0 || total > 65535)
            return false;
        inventory.output = inventory.MakeStack(recipe->outputId, total);
        inventory.output.meta = static_cast<uint16_t>(recipe->outputData);
        return true;
    }
}
