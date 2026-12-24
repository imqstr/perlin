#include "world/container/ContainerKind.hpp"
#include "world/inventory/request/Actions.hpp"
#include "world/level/block/BlockCatalog.hpp"

#include <algorithm>

namespace perlin::server::stackrequest {
    // Takes the enchantments off, all but the curses, and repairs with a second item of the same kind.
    bool Grind(StackWork& work, const Action&) {
        const ItemStack& first = work.inventory.craft[16];
        const ItemStack& second = work.inventory.craft[17];
        const ItemStack& item = first.Empty() ? second : first;
        const bool both = !first.Empty() && !second.Empty();
        const int most = MaxDurability(item.networkId);
        if (work.inventory.containerKind != container::Grindstone ||
            !work.OpenResult(Slot::GrindstoneResult) || item.Empty() ||
            (both && (first.networkId != second.networkId || most <= 0)) ||
            (!first.Empty() && !work.Require(Slot::GrindstoneInput, 16, 1)) ||
            (!second.Empty() && !work.Require(Slot::GrindstoneAdditional, 17, 1)))
            return false;
        ItemStack made = item;
        made.repairCost = 0;
        made.enchants.clear();
        if (both)
            made.damage = static_cast<uint16_t>(
                std::max(0, static_cast<int>(first.damage) + second.damage - most - most / 20));
        for (const ItemStack* input : {&first, &second})
            for (const auto& [id, level] : input->enchants)
                if ((id == enchant::Binding || id == enchant::Vanishing) && made.Enchant(id) == 0)
                    made.enchants.emplace_back(id, level);
        if (ItemNameOf(item.networkId) == "minecraft:enchanted_book" && made.enchants.empty())
            if (const auto* book = BlockCatalog::Instance().ItemByName("minecraft:book"))
                made.networkId = book->networkId;
        work.Offer(std::move(made));
        return true;
    }
}
