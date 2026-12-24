#pragma once
#include "protocol/Packets.hpp"
#include "world/inventory/Inventory.hpp"

#include <array>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace perlin::server {
    struct CraftRecipe;
    struct RecipeIngredient;
}

namespace perlin::server::stackrequest {
    using Slot = proto::ContainerSlotType;
    using Action = proto::ItemStackRequestActionsEntry;

    // A request on a copy of the inventory. It counts only when every action of it is allowed.
    struct StackWork {
        // Items that a craft takes, or has to take, from a slot.
        struct Used {
            Slot type;
            int slot;
            ItemStack item;
            int count;
        };

        StackWork(const PlayerInventory& inventory, const proto::ItemStackRequest& request, bool creative);

        // The stack in a slot, or null when the client means another one.
        ItemStack* Find(const proto::StackRequestSlotInfo& at);
        // Notes a changed slot, which gets a new stack id at the end.
        void Touch(Slot type, int slot);
        void Touch(const proto::StackRequestSlotInfo& at);
        // Opens the one result that a request may make. False for a second one.
        bool OpenResult(Slot type);
        // Whether something may be taken out of this slot: results only from the open one.
        bool MayTakeFrom(Slot type) const;
        // Armour that is bound to the player.
        bool Bound(Slot type, const ItemStack& stack) const;
        // The station takes exactly this from the slot. False when it is not there.
        bool Require(Slot type, int slot, int count);
        // One of the item, made by a station.
        void Offer(ItemStack made);

        PlayerInventory inventory;
        const proto::ItemStackRequest& request;
        const bool creative;
        RequestResult result;
        std::vector<int> mined; // hotbar slots of the tools that broke a block

        const CraftRecipe* recipe = nullptr;
        int times = 0;
        bool automatic = false;                 // from the recipe book, without a grid
        std::array<ItemStack, 54> gridBefore{}; // the inputs when the recipe was chosen
        std::vector<Used> consumed, required;
        bool offered = false;

    private:
        bool resultOpen = false;
        Slot resultType = Slot::CraftingOutput;
    };

    bool IsResult(Slot type);
    bool Matches(const RecipeIngredient& ingredient, const ItemStack& stack);
}
