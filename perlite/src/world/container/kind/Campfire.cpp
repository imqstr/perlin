#include "world/container/kind/Campfire.hpp"

#include "network/session/Session.hpp"
#include "server/level/DroppedItems.hpp"
#include "world/crafting/Recipes.hpp"
#include "world/inventory/ItemNbt.hpp"
#include "world/level/block/BlockCatalog.hpp"
#include "world/level/block/Blocks.hpp"
#include "world/level/levelgen/bedrock/BlockTraits.hpp"

#include <algorithm>

namespace perlin::server {
    namespace {
        constexpr int kCookTicks = 600;
        constexpr int kStation = 3;

        const SmeltRecipe* RecipeFor(const ItemStack& food) {
            const CatalogItem* item =
                food.Empty() ? nullptr : BlockCatalog::Instance().ItemById(food.networkId);
            return item ? Recipes::Instance().Smelt(item->name, kStation, food.meta) : nullptr;
        }
    }

    CampfireBehaviour::CampfireBehaviour(const BlockWorld& blocks, DroppedItems& items)
        : ContainerBehaviour({.slots = 4, .actorId = "Campfire"}), blocks(blocks), items(items) {}

    bool CampfireBehaviour::PutOn(BlockContainer& c, Session& by) {
        const ItemStack& held = by.Inventory().Held();
        const auto spot = std::ranges::find_if(c.slots, &ItemStack::Empty);
        if (!RecipeFor(held) || spot == c.slots.end())
            return false;
        *spot = held;
        spot->count = 1;
        c.timers[static_cast<size_t>(spot - c.slots.begin())] = 0;
        if (!by.Creative()) {
            by.Inventory().TakeHeld(1);
            by.SendHeldSlot();
        }
        return true;
    }

    ContainerNews CampfireBehaviour::Tick(BlockContainer& c) {
        if (bedrock::Blocks::Get().Flag(blocks.Read(c.at).value_or(BlockRegistry::kAir), "extinguished"))
            return ContainerNews::None;
        for (size_t i = 0; i < c.slots.size(); i++) {
            if (c.slots[i].Empty() || ++c.timers[i] < kCookTicks)
                continue;
            if (const SmeltRecipe* recipe = RecipeFor(c.slots[i])) {
                ItemStack cooked;
                cooked.networkId = recipe->outputId;
                cooked.count = static_cast<uint16_t>(recipe->outputCount);
                cooked.meta = static_cast<uint16_t>(recipe->outputData);
                items.Spawn(cooked, {c.at.dimension, c.at.x + 0.5, c.at.y + 1.0, c.at.z + 0.5, 0, 0.1, 0});
            }
            c.slots[i] = {};
            c.timers[i] = 0;
        }
        return ContainerNews::None;
    }

    void CampfireBehaviour::Save(const BlockContainer& c, nbt::Value& out) const {
        for (size_t i = 0; i < c.timers.size(); ++i) {
            const std::string number = std::to_string(i + 1);
            out.SetInt("ItemTime" + number, c.timers[i]);
            if (!c.slots[i].Empty())
                out.Set("Item" + number, ItemToNbt(c.slots[i], static_cast<int>(i)));
        }
    }

    void CampfireBehaviour::Load(BlockContainer& c, const nbt::Value& in) const {
        for (size_t i = 0; i < c.timers.size(); ++i) {
            const std::string number = std::to_string(i + 1);
            if (const auto* item = in.Find("Item" + number))
                ItemFromNbt(*item, nullptr, c.slots[i]);
            c.timers[i] = static_cast<int>(std::clamp<int64_t>(in.Int("ItemTime" + number), 0, kCookTicks));
        }
    }
}
