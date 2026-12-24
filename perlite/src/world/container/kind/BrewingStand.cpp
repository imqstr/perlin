#include "world/container/kind/BrewingStand.hpp"

#include "network/session/Session.hpp"
#include "world/level/block/BlockCatalog.hpp"

#include <algorithm>
#include <optional>
#include <span>

namespace perlin::server {
    namespace {
        constexpr int kIngredient = 0, kPowder = 4;
        constexpr int kBrewTicks = 400, kBrewsPerPowder = 20;

        std::string NameOf(const ItemStack& stack) {
            const CatalogItem* item = BlockCatalog::Instance().ItemById(stack.networkId);
            return item ? item->name : std::string();
        }

        std::span<ItemStack> Bottles(BlockContainer& c) {
            return std::span(c.slots).subspan(1, 3);
        }

        // The bottle after the ingredient, or nothing when it does not brew.
        std::optional<ItemStack> Brewed(const ItemStack& bottle, const ItemStack& ingredient) {
            ItemStack out = bottle;
            if (bottle.Empty() || ingredient.Empty() ||
                !BrewResult(bottle.networkId, bottle.meta, ingredient.networkId, out.networkId, out.meta))
                return std::nullopt;
            return out;
        }

        int Saved(const nbt::Value& in, const char* key, int most) {
            return static_cast<int>(std::clamp<int64_t>(in.Int(key), 0, most));
        }
    }

    BrewingStandBehaviour::BrewingStandBehaviour()
        : ContainerBehaviour({.slots = 5,
                              .window = proto::WindowType::BrewingStand,
                              .slotType = proto::ContainerSlotType::BrewingInput,
                              .actorId = "BrewingStand"}) {}

    ContainerNews BrewingStandBehaviour::Tick(BlockContainer& c) {
        ItemStack& ingredient = c.slots[kIngredient];
        ItemStack& powder = c.slots[kPowder];
        const bool brews = std::ranges::any_of(Bottles(c), [&](const ItemStack& bottle) {
            return Brewed(bottle, ingredient).has_value();
        });
        bool changed = false;
        if (brews && c.burn <= 0 && NameOf(powder) == "minecraft:blaze_powder") {
            c.burn = c.burnMax = kBrewsPerPowder;
            if (--powder.count == 0)
                powder = {};
            changed = true;
        }
        if (brews && c.burn > 0) {
            if (c.cook == 0)
                c.cook = kBrewTicks;
            if (--c.cook == 0) {
                for (ItemStack& bottle : Bottles(c))
                    bottle = Brewed(bottle, ingredient).value_or(bottle);
                if (--ingredient.count == 0)
                    ingredient = {};
                c.burn--;
                changed = true;
            }
        } else if (c.cook > 0) {
            c.cook = 0;
            changed = true;
        }
        return changed ? ContainerNews::Slots : ContainerNews::Progress;
    }

    std::vector<int> BrewingStandBehaviour::Inputs(const BlockContainer&, const ItemStack& item,
                                                   int face) const {
        if (face == 1)
            return BrewIngredient(item.networkId) ? std::vector{kIngredient} : std::vector<int>{};
        if (face == 0)
            return {};
        const std::string name = NameOf(item);
        if (name == "minecraft:blaze_powder")
            return {kPowder};
        if (name == "minecraft:potion" || name == "minecraft:splash_potion" ||
            name == "minecraft:lingering_potion" || name == "minecraft:glass_bottle")
            return {1, 2, 3};
        return {};
    }

    int BrewingStandBehaviour::Limit(int slot, int16_t item) const {
        return slot >= 1 && slot <= 3 ? 1 : MaxStack(item);
    }

    std::vector<int> BrewingStandBehaviour::Outputs(const BlockContainer&) const {
        return {1, 2, 3};
    }

    void BrewingStandBehaviour::IngredientChanged(BlockContainer& c) {
        c.cook = 0;
    }

    void BrewingStandBehaviour::SendProgress(Session& to, const BlockContainer& c) const {
        to.SendWindowData(0, c.cook);
        to.SendWindowData(1, c.burn);
        to.SendWindowData(2, c.burnMax);
    }

    void BrewingStandBehaviour::Save(const BlockContainer& c, nbt::Value& out) const {
        out.SetShort("CookTime", static_cast<int16_t>(c.cook));
        out.SetShort("FuelAmount", static_cast<int16_t>(c.burn));
        out.SetShort("FuelTotal", static_cast<int16_t>(c.burnMax));
    }

    void BrewingStandBehaviour::Load(BlockContainer& c, const nbt::Value& in) const {
        c.cook = Saved(in, "CookTime", kBrewTicks);
        c.burn = Saved(in, "FuelAmount", 32767);
        c.burnMax = Saved(in, "FuelTotal", 32767);
    }
}
