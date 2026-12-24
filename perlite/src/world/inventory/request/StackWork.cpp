#include "world/inventory/request/StackWork.hpp"

#include "world/crafting/Recipes.hpp"

#include <algorithm>

namespace perlin::server::stackrequest {
    bool IsResult(Slot type) {
        return type == Slot::CreativeOutput || type == Slot::CraftingOutput ||
               type == Slot::SmithingTableResult || type == Slot::StonecutterResult ||
               type == Slot::AnvilResult || type == Slot::GrindstoneResult || type == Slot::LoomResult ||
               type == Slot::CartographyResult;
    }

    bool Matches(const RecipeIngredient& ingredient, const ItemStack& stack) {
        return !stack.Empty() && Recipes::Matches(ingredient, ItemNameOf(stack.networkId), stack.meta);
    }

    StackWork::StackWork(const PlayerInventory& from, const proto::ItemStackRequest& request, bool creative)
        : inventory(from), request(request), creative(creative) {
        inventory.output = {};
    }

    ItemStack* StackWork::Find(const proto::StackRequestSlotInfo& at) {
        ItemStack* stack = inventory.Resolve(at.slotType.containerId, at.slot);
        // Below zero the client names a stack it only predicts, and old clients send zero.
        const bool same = stack && (at.stackId <= 0 || (!stack->Empty() && at.stackId == stack->stackId));
        return same ? stack : nullptr;
    }

    void StackWork::Touch(Slot type, int slot) {
        const auto key = std::make_pair(type, slot);
        if (std::ranges::find(result.touched, key) == result.touched.end())
            result.touched.push_back(key);
    }

    void StackWork::Touch(const proto::StackRequestSlotInfo& at) {
        if (!IsResult(at.slotType.containerId))
            Touch(at.slotType.containerId, at.slot);
    }

    bool StackWork::OpenResult(Slot type) {
        resultType = type;
        return !std::exchange(resultOpen, true);
    }

    bool StackWork::MayTakeFrom(Slot type) const {
        return !IsResult(type) || (resultOpen && type == resultType);
    }

    bool StackWork::Bound(Slot type, const ItemStack& stack) const {
        return !creative && type == Slot::Armor && !stack.Empty() && stack.Enchant(enchant::Binding) > 0;
    }

    bool StackWork::Require(Slot type, int slot, int count) {
        if (count == 0)
            return true;
        const ItemStack* stack = inventory.Resolve(type, slot);
        if (!stack || stack->Empty() || count > stack->count)
            return false;
        required.push_back({type, slot, *stack, count});
        return true;
    }

    void StackWork::Offer(ItemStack made) {
        offered = true;
        made.count = 1;
        made.stackId = inventory.NewStackId();
        inventory.output = std::move(made);
    }
}
