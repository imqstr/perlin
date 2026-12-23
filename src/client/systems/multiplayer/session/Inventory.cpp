#include "client/systems/multiplayer/GameSession.hpp"
#include <algorithm>
#include <utility>

namespace perlin {
    using proto::ItemV4;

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

    bool GameSession::ContainerJustOpened() const {
        return inventoryWindow.chestJustOpened || inventoryWindow.workbenchJustOpened;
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

    GameSession::InventoryView GameSession::GetInventory() const {
        return inventory;
    }

    void GameSession::TickItemCooldowns() {
        cooldowns.running.Tick();
    }

    int32_t GameSession::ItemCooldownTicks(std::string_view itemName) const {
        const auto* cooldown = cooldowns.find(itemName);
        return cooldown ? cooldowns.running.Remaining(cooldown->category) : 0;
    }

    float GameSession::ItemCooldownProgress(std::string_view itemName) const {
        const auto* cooldown = cooldowns.find(itemName);
        return cooldown ? cooldowns.running.Progress(cooldown->category) : 0.0f;
    }

    bool GameSession::ItemUseOnCooldown(std::string_view itemName) const {
        const auto* cooldown = cooldowns.find(itemName);
        return cooldown && cooldown->type == itemcooldown::Type::Use &&
               cooldowns.running.Active(cooldown->category);
    }

    bool GameSession::ItemAttackOnCooldown(std::string_view itemName) const {
        const auto* cooldown = cooldowns.find(itemName);
        return cooldown && cooldown->type == itemcooldown::Type::Attack &&
               cooldowns.running.Active(cooldown->category);
    }

    bool GameSession::CanStartUsingHeldItem(bool) const {
        const auto& item =
            useOffhand ? inventory.offhand : inventory.hotbar[std::clamp(inventory.selected, 0, 8)];
        return !item.Empty();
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
