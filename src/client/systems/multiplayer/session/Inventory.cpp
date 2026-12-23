#include "client/systems/multiplayer/GameSession.hpp"
#include "client/systems/multiplayer/bedrock/inventory/Actions.hpp"
#include "client/systems/multiplayer/ItemNbtInfo.hpp"
#include "world/item/Items.hpp"
#include <algorithm>
#include <utility>

namespace perlin {
    using proto::ItemV4;

    namespace {
        bool IsChargedCrossbow(const GameSession::ItemStackInfo& item,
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

    session::InventoryActions& GameSession::Inventory() {
        if (gameEdition() == SessionEdition::Java)
            return javaInventory;
        return inventoryState;
    }

    void GameSession::PumpInventory() {
        // Keep queued clicks until resume. The network pump can still accept an outstanding reply.
        if (!worldState.IsEmbeddedPaused())
            Inventory().Pump();
    }

    bool GameSession::DropInventorySlot(int slot, bool whole) {
        if (slot < 0 || slot > 35)
            return false;
        return Inventory().SendDropRequest(slot, whole ? 0 : 1);
    }

    bool GameSession::TakeChestOpened() {
        return std::exchange(inventoryWindow.chestJustOpened, false);
    }

    bool GameSession::TakeWorkbenchOpened() {
        return std::exchange(inventoryWindow.workbenchJustOpened, false);
    }

    GameSession::CreativeCatalog GameSession::Creative() const {
        return creative;
    }

    uint32_t GameSession::CreativeVersion() const {
        return creative.version;
    }

    bool GameSession::TakeHorseOpened() {
        return std::exchange(inventoryState.horseJustOpened, false);
    }

    std::vector<GameSession::RecipeEntry> GameSession::GetRecipes(int side) const {
        if (gameEdition() == SessionEdition::Java)
            return javaInventory.Recipes(side);

        const bool filterLocked = inventoryState.RecipeBookUsesUnlocks();
        std::vector<RecipeEntry> out;
        std::vector<bool> unlocked;
        std::map<std::string, size_t> byKey;
        for (size_t ri = 0; ri < inventoryState.recipes.size(); ri++) {
            const auto& r = inventoryState.recipes[ri];
            if (r.shaped ? (r.w > side || r.h > side) : (static_cast<int>(r.in.size()) > side * side))
                continue;
            int counts[36];
            for (int i = 0; i < 36; i++)
                counts[i] = (i < 9 ? inventory.hotbar[i] : inventory.main[i - 9]).count;
            bool craftable = true;
            for (const auto& src : r.in) {
                if (src.empty)
                    continue;
                bool found = false;
                for (int i = 0; i < 36 && !found; i++) {
                    const ItemStackInfo& it = i < 9 ? inventory.hotbar[i] : inventory.main[i - 9];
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
                RecipeEntry& prev = out[seen->second];
                if (craftable && !prev.craftable) {
                    prev.craftable = true;
                    prev.index = static_cast<int>(ri);
                }
                continue;
            }
            byKey[key] = out.size();
            RecipeEntry e;
            e.index = static_cast<int>(ri);
            e.craftable = craftable;
            e.out = r.outInfo;
            out.push_back(std::move(e));
            unlocked.push_back(inventoryState.recipeUnlocks.Allows(r.id, r.alwaysUnlocked));
        }
        if (filterLocked) {
            std::vector<RecipeEntry> visible;
            for (size_t i = 0; i < out.size(); i++)
                if (unlocked[i])
                    visible.push_back(std::move(out[i]));
            return visible;
        }
        return out;
    }

    bool GameSession::IsCraftAddr(int a) {
        return (a >= inventory::kCraft0 && a < inventory::kOutput) ||
               (a >= inventory::kWork0 && a < inventory::kPlayerSlots);
    }

    EquipmentSnapshot<GameSession::ItemStackInfo> GameSession::GetEquipment() const {
        EquipmentSnapshot<ItemStackInfo> out;
        ReadEquipment(out);
        return out;
    }

    void GameSession::ReadEquipment(EquipmentSnapshot<ItemStackInfo>& out) const {
        CopyEquipmentInto(inventory, out);
    }

    std::array<GameSession::ItemStackInfo, 4> GameSession::GetArmor() const {
        return CopyArmor<ItemStackInfo>(inventory);
    }

    GameSession::ItemStackInfo GameSession::GetArmorItem(unsigned slot) const {
        return slot < 4 ? inventory.armor[slot] : ItemStackInfo{};
    }

    int64_t GameSession::InventoryHorseEntity() const {
        return inventory.horseEntity;
    }

    void GameSession::SetUseOffhand(bool v) {
        useOffhand = v;
    }

    bool GameSession::UsingOffhand() const {
        return useOffhand;
    }

    void GameSession::SetAttackOffhand(bool v) {
        attackOffhand = v;
    }

    bool GameSession::WorkbenchOpen() const {
        return inventoryWindow.workbenchOpen;
    }

    bool GameSession::ChestOpen() const {
        return inventory.chestOpen || inventory.furnaceKind >= 0;
    }

    bool GameSession::HorseOpen() const {
        return inventory.horseOpen;
    }

    bool GameSession::InventoryIsOpen() const {
        return inventoryWindow.open;
    }

    std::vector<std::string> GameSession::ItemNameList() {
        std::vector<std::string> out;
        out.reserve(inventoryState.itemNames.size());
        for (const auto& [id, name] : inventoryState.itemNames)
            out.push_back(name);
        return out;
    }

    void GameSession::ResetSessionItems() {
        previewOffhand = false;
        inventoryState.ResetRevisions();
        inventoryState.itemCooldowns.Clear();
        inventoryState.ResetContainerState();
        inventoryState.ForgetInventoryRequests(false);
    }

    void GameSession::ResetCreativeCatalog() {
        inventoryState.recipeUnlocks.Clear();
        creative.groups.clear();
        creative.items.clear();
        ++creative.version;
        inventoryState.creativeRaw.clear();
    }

    GameSession::InventoryView GameSession::GetInventory() const {
        return inventory;
    }

    void GameSession::TickItemCooldowns() {
        inventoryState.itemCooldowns.Tick();
    }

    int32_t GameSession::ItemCooldownTicks(std::string_view itemName) const {
        const auto it = inventoryState.itemCooldownDefinitions.find(itemName);
        return it == inventoryState.itemCooldownDefinitions.end()
                   ? 0
                   : inventoryState.itemCooldowns.Remaining(it->second.category);
    }

    float GameSession::ItemCooldownProgress(std::string_view itemName) const {
        const auto it = inventoryState.itemCooldownDefinitions.find(itemName);
        if (it == inventoryState.itemCooldownDefinitions.end())
            return 0.0f;
        return inventoryState.itemCooldowns.Progress(it->second.category);
    }

    bool GameSession::ItemUseOnCooldown(std::string_view itemName) const {
        const auto it = inventoryState.itemCooldownDefinitions.find(itemName);
        return it != inventoryState.itemCooldownDefinitions.end() &&
               it->second.type == itemcooldown::Type::Use &&
               inventoryState.itemCooldowns.Active(it->second.category);
    }

    bool GameSession::ItemAttackOnCooldown(std::string_view itemName) const {
        const auto it = inventoryState.itemCooldownDefinitions.find(itemName);
        return it != inventoryState.itemCooldownDefinitions.end() &&
               it->second.type == itemcooldown::Type::Attack &&
               inventoryState.itemCooldowns.Active(it->second.category);
    }

    bool GameSession::HeldItemUseOnCooldown() const {
        const int selected = std::clamp(inventory.selected, 0, 8);
        if (gameEdition() == SessionEdition::Java) {
            const auto& item = useOffhand ? inventory.offhand : inventory.hotbar[selected];
            return inventoryState.itemCooldowns.Active(item.name);
        }

        const ItemV4& item = useOffhand ? inventoryState.extraRaw[inventory::kOffhand - inventory::kArmor0]
                                        : inventoryState.inventoryRaw[selected];
        return inventoryState.ItemOnCooldown(item, itemcooldown::Type::Use);
    }

    bool GameSession::HeldItemIsChargedCrossbow() const {
        const auto& item =
            useOffhand ? inventory.offhand : inventory.hotbar[std::clamp(inventory.selected, 0, 8)];
        return IsChargedCrossbow(item, inventoryState.itemNames);
    }

    bool GameSession::CanStartUsingHeldItem(bool inWaterOrRain) const {
        const int selected = std::clamp(inventory.selected, 0, 8);
        const auto& item = useOffhand ? inventory.offhand : inventory.hotbar[selected];
        if (item.Empty())
            return false;
        if (item.name == "minecraft:crossbow")
            return !IsChargedCrossbow(item, inventoryState.itemNames);
        const auto& definition = items::find(item.name);
        if (definition.useKind != items::UseKind::Trident && definition.useKind != items::UseKind::Spear)
            return true;
        const ItemV4& raw = useOffhand ? inventoryState.extraRaw[inventory::kOffhand - inventory::kArmor0]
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

    int GameSession::HeldItemEnchantLevel(int id) const {
        const int selected = std::clamp(inventory.selected, 0, 8);
        if (gameEdition() == SessionEdition::Java) {
            for (const auto& [enchant, level] : inventory.hotbar[selected].enchants)
                if (enchant == id)
                    return level;
            return 0;
        }
        const ItemV4& raw = useOffhand ? inventoryState.extraRaw[inventory::kOffhand - inventory::kArmor0]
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

    int GameSession::WaterWalkSpeedEnchant() const {
        int level = 0;
        for (const auto& item : inventory.armor)
            for (const auto& [id, enchantLevel] : item.enchants)
                if (id == Rules().depthStrider)
                    level = std::max(level, enchantLevel);
        return level;
    }

    int GameSession::SoulSpeedEnchant() const {
        int level = 0;

        for (const auto& [id, enchantLevel] : inventory.armor[3].enchants)
            if (id == 36)
                level = std::max(level, enchantLevel);
        return level;
    }

    int GameSession::SwiftSneakEnchant() const {
        int level = 0;

        for (const auto& [id, enchantLevel] : inventory.armor[2].enchants)
            if (id == 37)
                level = std::max(level, enchantLevel);
        return level;
    }

}
