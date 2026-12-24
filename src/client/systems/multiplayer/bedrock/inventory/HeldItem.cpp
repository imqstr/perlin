#include "client/systems/multiplayer/bedrock/GameSession.hpp"
#include "client/systems/multiplayer/ItemNbtInfo.hpp"
#include "client/systems/multiplayer/bedrock/inventory/Actions.hpp"
#include "world/item/Items.hpp"

#include <algorithm>
#include <bit>
#include <utility>

namespace perlin {
    using proto::ItemV4;

    namespace {
        bool IsChargedCrossbow(const session::ItemStackInfo& item,
                               const std::map<int, std::string>& registry) {
            if (item.Empty() || item.name != "minecraft:crossbow" || item.chargedItemCount <= 0 ||
                item.chargedItemName.empty() || item.chargedItemName == "minecraft:air")
                return false;
            // Native loaded-state detection checks a resolved non-null item,
            // without restricting it to the vanilla projectile whitelist.
            return std::ranges::any_of(registry, [&](const auto& entry) {
                return entry.first != 0 && entry.second == item.chargedItemName;
            });
        }
    }

    std::vector<session::RecipeEntry> bedrock::GameSession::GetRecipes(int side) const {
        const bool filterLocked = inventoryState.RecipeBookUsesUnlocks();
        std::vector<session::RecipeEntry> out;
        std::vector<bool> unlocked;
        std::map<std::string, size_t> byKey;
        for (size_t ri = 0; ri < inventoryState.recipes.size(); ri++) {
            const auto& r = inventoryState.recipes[ri];
            if (r.shaped ? (r.w > side || r.h > side) : (static_cast<int>(r.in.size()) > side * side))
                continue;
            int counts[36];
            for (int i = 0; i < 36; i++)
                counts[i] = (i < 9 ? Carried().inventory.hotbar[i] : Carried().inventory.main[i - 9]).count;
            bool craftable = true;
            for (const auto& src : r.in) {
                if (src.empty)
                    continue;
                bool found = false;
                for (int i = 0; i < 36 && !found; i++) {
                    const session::ItemStackInfo& it =
                        i < 9 ? Carried().inventory.hotbar[i] : Carried().inventory.main[i - 9];
                    if (counts[i] > 0 && !it.Empty() && src.Matches(it)) {
                        counts[i]--;
                        found = true;
                    }
                }
                if (!found) {
                    craftable = false;
                    break;
                }
            }
            const std::string key = r.outInfo.name + ";" + std::to_string(r.outInfo.aux) + ";" +
                                    std::to_string(r.outInfo.blockRuntimeId) + ";" +
                                    std::to_string(r.outInfo.count);
            if (const auto seen = byKey.find(key); seen != byKey.end()) {
                unlocked[seen->second] =
                    unlocked[seen->second] || inventoryState.recipeUnlocks.Allows(r.id, r.alwaysUnlocked);
                session::RecipeEntry& prev = out[seen->second];
                if (craftable && !prev.craftable) {
                    prev.craftable = true;
                    prev.index = static_cast<int>(ri);
                }
                continue;
            }
            byKey[key] = out.size();
            session::RecipeEntry e;
            e.index = static_cast<int>(ri);
            e.craftable = craftable;
            e.out = r.outInfo;
            out.push_back(std::move(e));
            unlocked.push_back(inventoryState.recipeUnlocks.Allows(r.id, r.alwaysUnlocked));
        }
        if (filterLocked) {
            std::vector<session::RecipeEntry> visible;
            for (size_t i = 0; i < out.size(); i++)
                if (unlocked[i])
                    visible.push_back(std::move(out[i]));
            return visible;
        }
        return out;
    }

    bool bedrock::GameSession::TakeHorseOpened() {
        return std::exchange(inventoryState.horseJustOpened, false);
    }

    std::vector<std::string> bedrock::GameSession::ItemNameList() const {
        std::vector<std::string> out;
        out.reserve(inventoryState.itemNames.size());
        for (const auto& [id, name] : inventoryState.itemNames)
            out.push_back(name);
        return out;
    }

    void bedrock::GameSession::ResetSessionItems() {
        Carried().offhandParity = false;
        inventoryState.ResetRevisions();
        Cooldowns().running.Clear();
        inventoryState.ResetContainerState();
        inventoryState.ForgetInventoryRequests(false);
    }

    void bedrock::GameSession::ResetCreativeCatalog() {
        inventoryState.recipeUnlocks.Clear();
        Carried().creative.groups.clear();
        Carried().creative.items.clear();
        ++Carried().creative.version;
        inventoryState.creativeRaw.clear();
    }

    bool bedrock::GameSession::HeldItemUseOnCooldown() const {
        const int selected = std::clamp(Carried().inventory.selected, 0, 8);
        const ItemV4& item = Carried().useOffhand
                                 ? inventoryState.extraRaw[inventory::kOffhand - inventory::kArmor0]
                                 : inventoryState.inventoryRaw[selected];
        return inventoryState.ItemOnCooldown(item, itemcooldown::Type::Use);
    }

    bool bedrock::GameSession::HeldItemIsChargedCrossbow() const {
        const auto& item = Carried().Held();
        return IsChargedCrossbow(item, inventoryState.itemNames);
    }

    bool bedrock::GameSession::CanStartUsingHeldItem(bool inWaterOrRain) const {
        const int selected = std::clamp(Carried().inventory.selected, 0, 8);
        const auto& item = Carried().Held();
        if (item.Empty())
            return false;
        if (item.name == "minecraft:crossbow")
            return !IsChargedCrossbow(item, inventoryState.itemNames);
        const auto& definition = items::find(item.name);
        if (definition.useKind != items::UseKind::Trident && definition.useKind != items::UseKind::Spear)
            return true;
        const ItemV4& raw = Carried().useOffhand
                                ? inventoryState.extraRaw[inventory::kOffhand - inventory::kArmor0]
                                : inventoryState.inventoryRaw[selected];
        const auto* nbt = bedrock::actions::NbtOf(raw);
        if (!nbt)
            return true;
        const ItemNbtInfo parsed = ParseItemNbt(*nbt);
        if (!parsed.ok)
            return true;
        // TridentItem::use reads the low signed short of the root IntTag.
        const int16_t damage =
            parsed.damageTagType == 3 ? std::bit_cast<int16_t>(static_cast<uint16_t>(parsed.damage)) : 0;
        if (damage >= definition.maxDurability)
            return false;
        // EnchantUtils::getEnchantLevel uses the active "ench" list, not
        // StoredEnchantments, and selects the first matching enchantment.
        for (const auto& [id, level] : parsed.activeEnchants)
            if (id == 30)
                return level == 0 || inWaterOrRain;
        return true;
    }

    int bedrock::GameSession::HeldItemEnchantLevel(int id) const {
        const int selected = std::clamp(Carried().inventory.selected, 0, 8);
        const ItemV4& raw = Carried().useOffhand
                                ? inventoryState.extraRaw[inventory::kOffhand - inventory::kArmor0]
                                : inventoryState.inventoryRaw[selected];
        if (raw.networkId == 0 || raw.count == 0)
            return 0;
        const auto* nbt = bedrock::actions::NbtOf(raw);
        if (!nbt)
            return 0;
        const ItemNbtInfo parsed = ParseItemNbt(*nbt);
        if (parsed.ok)
            for (const auto& [enchant, level] : parsed.activeEnchants)
                if (enchant == id)
                    return level;
        return 0;
    }
}
