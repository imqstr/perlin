#include "world/container/kind/Furnace.hpp"

#include "network/session/Session.hpp"
#include "server/level/WorldClock.hpp"
#include "world/crafting/Recipes.hpp"
#include "world/level/block/BlockCatalog.hpp"
#include "world/level/block/Blocks.hpp"

#include <algorithm>

namespace perlin::server {
    namespace {
        enum Slot { Ingredient, Fuel, Result };

        std::string_view NameOf(const ItemStack& stack) {
            const CatalogItem* item = BlockCatalog::Instance().ItemById(stack.networkId);
            return item ? std::string_view(item->name) : std::string_view();
        }
        int Saved(const nbt::Value& in, const char* key, int most) {
            return static_cast<int>(std::clamp<int64_t>(in.Int(key), 0, most));
        }
    }

    FurnaceBehaviour::FurnaceBehaviour(const Shape& shape, int station, BlockWorld& blocks,
                                       const WorldClock& clock)
        : ContainerBehaviour(shape), station(station), blocks(blocks), clock(clock) {}

    bool FurnaceBehaviour::Refuel(BlockContainer& c) const {
        ItemStack& fuel = c.slots[Fuel];
        const std::string_view name = NameOf(fuel);
        const int ticks = fuel.Empty() ? 0 : Recipes::FuelTicks(name) / (station == 0 ? 1 : 2);
        if (ticks <= 0)
            return false;
        c.burn = c.burnMax = ticks;
        const CatalogItem* bucket = name == "minecraft:lava_bucket"
                                        ? BlockCatalog::Instance().ItemByName("minecraft:bucket")
                                        : nullptr;
        if (bucket)
            fuel.networkId = bucket->networkId;
        else if (--fuel.count == 0)
            fuel = {};
        return true;
    }

    ContainerNews FurnaceBehaviour::Tick(BlockContainer& c) {
        ItemStack& in = c.slots[Ingredient];
        ItemStack& out = c.slots[Result];
        const SmeltRecipe* recipe =
            in.Empty() ? nullptr : Recipes::Instance().Smelt(NameOf(in), station, in.meta);
        ItemStack result;
        if (recipe) {
            result.networkId = recipe->outputId;
            result.meta = static_cast<uint16_t>(recipe->outputData);
            result.count = static_cast<uint16_t>(recipe->outputCount);
        }
        const bool room =
            recipe &&
            (out.Empty() || (out.Same(result) && out.count + result.count <= MaxStack(out.networkId)));
        const bool wasLit = c.burn > 0;
        c.burn = std::max(0, c.burn - 1);
        bool changed = c.burn == 0 && room && Refuel(c);
        if (c.burn > 0 && room) {
            if (++c.cook >= (station == 0 ? 200 : 100)) {
                c.cook = 0;
                result.count = static_cast<uint16_t>(result.count + (out.Empty() ? 0 : out.count));
                out = result;
                if (--in.count == 0)
                    in = {};
                changed = true;
            }
        } else {
            c.cook = std::max(0, c.cook - 2);
        }
        const bool lit = c.burn > 0;
        if (lit != wasLit)
            ShowFlame(c.at, lit);
        if (changed) {
            // New numbers, so that a client does not take the stacks for the ones it knows.
            for (size_t i = 0; i < c.slots.size(); i++)
                if (!c.slots[i].Empty())
                    c.slots[i].stackId = static_cast<int32_t>((clock.tick & 0x3FFFFFFF) + i);
            return ContainerNews::Slots;
        }
        return lit != wasLit || (lit && clock.tick % 5 == 0) ? ContainerNews::Progress : ContainerNews::None;
    }

    void FurnaceBehaviour::ShowFlame(const BlockPos& at, bool lit) const {
        constexpr std::string_view kLit = "minecraft:lit_";
        auto& registry = BlockRegistry::Instance();
        const uint16_t block = blocks.Read(at).value_or(BlockRegistry::kAir);
        std::string name = registry.Name(block);
        if (name.starts_with(kLit) == lit)
            return;
        name = lit ? std::string(kLit) + name.substr(name.find(':') + 1)
                   : "minecraft:" + name.substr(kLit.size());
        blocks.Write(at, registry.Intern(name, registry.States(block)));
    }

    std::vector<int> FurnaceBehaviour::Inputs(const BlockContainer&, const ItemStack& item, int face) const {
        if (face == 1)
            return {Ingredient};
        const std::string_view name = NameOf(item);
        if (face != 0 && (Recipes::FuelTicks(name) > 0 || name == "minecraft:bucket"))
            return {Fuel};
        return {};
    }

    std::vector<int> FurnaceBehaviour::Outputs(const BlockContainer& c) const {
        if (NameOf(c.slots[Fuel]) == "minecraft:bucket")
            return {Result, Fuel};
        return {Result};
    }

    void FurnaceBehaviour::IngredientChanged(BlockContainer& c) {
        c.cook = 0;
    }

    void FurnaceBehaviour::SendProgress(Session& to, const BlockContainer& c) const {
        to.SendWindowData(0, c.cook);
        to.SendWindowData(1, c.burn);
        to.SendWindowData(2, c.burnMax);
    }

    void FurnaceBehaviour::Save(const BlockContainer& c, nbt::Value& out) const {
        out.SetShort("BurnTime", static_cast<int16_t>(c.burn));
        out.SetShort("BurnDuration", static_cast<int16_t>(c.burnMax));
        out.SetShort("CookTime", static_cast<int16_t>(c.cook));
    }

    void FurnaceBehaviour::Load(BlockContainer& c, const nbt::Value& in) const {
        c.burn = Saved(in, "BurnTime", 32767);
        c.burnMax = Saved(in, "BurnDuration", 32767);
        c.cook = Saved(in, "CookTime", 400);
    }
}
