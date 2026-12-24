#include "world/container/ContainerKind.hpp"
#include "world/inventory/request/Actions.hpp"

namespace perlin::server::stackrequest {
    // Repairs, joins and renames, for levels.
    bool UseAnvil(StackWork& work, const Action& action) {
        auto& inventory = work.inventory;
        if (inventory.containerKind != container::Anvil || !work.OpenResult(Slot::AnvilResult))
            return false;
        const auto& names = work.request.customNames;
        const bool named =
            action.filteredStringIndex >= 0 && static_cast<size_t>(action.filteredStringIndex) < names.size();
        int cost = 0, material = 0;
        ItemStack made = AnvilResult(
            inventory.craft[1], inventory.craft[2],
            named ? names[static_cast<size_t>(action.filteredStringIndex)] : std::string(), cost, material);
        if (made.Empty() || (!work.creative && (cost >= 40 || inventory.levels < cost)) ||
            !work.Require(Slot::AnvilInput, 1, 1) || !work.Require(Slot::AnvilMaterial, 2, material))
            return false;
        work.Offer(std::move(made));
        work.result.levelsSpent = work.creative ? 0 : cost;
        return true;
    }
}
