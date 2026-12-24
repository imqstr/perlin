#include "world/inventory/request/Actions.hpp"
#include "world/level/block/BlockCatalog.hpp"

#include <algorithm>

namespace perlin::server::stackrequest {
    // The offer of the table that the player picked, for lapis lazuli and levels.
    bool Enchant(StackWork& work, const Action& action) {
        auto& inventory = work.inventory;
        const ItemStack& item = inventory.craft[14];
        if (item.Empty() || !work.OpenResult(Slot::CraftingOutput))
            return false;
        const auto picks = [&](const PlayerInventory::EnchantOffer& offer) {
            return static_cast<uint32_t>(offer.optionId) == action.recipeNetworkId;
        };
        const auto shown = std::ranges::find_if(inventory.enchantOffers, picks);
        // The item may have changed since the offer was shown.
        const auto offers = EnchantOffers(item, inventory.bookshelves, inventory.enchantSeed);
        const auto offer = std::ranges::find_if(offers, picks);
        if (shown == inventory.enchantOffers.end() || offer == offers.end() || shown->cost != offer->cost ||
            shown->enchants != offer->enchants)
            return false;
        // The first offer costs one level and one lapis lazuli, the third three.
        const int row = offer->optionId - static_cast<int32_t>(inventory.enchantSeed % 100000) * 4 - 1;
        if (row < 0 || row > 2 || !work.Require(Slot::EnchantingInput, 14, 1))
            return false;
        if (!work.creative && (inventory.levels < offer->cost ||
                               ItemNameOf(inventory.craft[15].networkId) != "minecraft:lapis_lazuli" ||
                               !work.Require(Slot::EnchantingLapis, 15, row + 1)))
            return false;
        ItemStack made = item;
        made.enchants = offer->enchants;
        if (ItemNameOf(item.networkId) == "minecraft:book")
            if (const auto* book = BlockCatalog::Instance().ItemByName("minecraft:enchanted_book"))
                made.networkId = book->networkId;
        work.Offer(std::move(made));
        work.result.levelsSpent = work.creative ? 0 : row + 1;
        work.result.enchanted = true;
        return true;
    }
}
