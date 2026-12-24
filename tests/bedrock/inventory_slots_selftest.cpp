#include "client/screen/screens/inventory/SlotAddress.hpp"
#include "client/systems/multiplayer/InventorySlots.hpp"

#include <gtest/gtest.h>

using namespace perlin;

TEST(InventorySlots, PendingSlotCount) {
    using C = proto::ContainerSlotType;
    using inventory::ResponseAddress;
    EXPECT_EQ(inventory::PendingSlotCount(27, 1, false, false), 27);
    EXPECT_EQ(inventory::PendingSlotCount(27, 54, false, false), 54);
    EXPECT_EQ(inventory::PendingSlotCount(27, 9, true, false), 9);
    EXPECT_EQ(inventory::PendingSlotCount(27, 0, true, false), 27);
    EXPECT_EQ(inventory::PendingSlotCount(3, 54, true, true), 3);
}

TEST(InventorySlots, ResponsesNameTheirSlot) {
    using C = proto::ContainerSlotType;
    using inventory::ResponseAddress;
    const inventory::ContainerState closed;
    EXPECT_EQ(ResponseAddress(C::Hotbar, 0, closed), 0);
    EXPECT_EQ(ResponseAddress(C::Hotbar, 8, closed), 8);
    EXPECT_EQ(ResponseAddress(C::Hotbar, 9, closed), -1);
    EXPECT_EQ(ResponseAddress(C::Hotbar, 40, closed), -1);
    EXPECT_EQ(ResponseAddress(C::HotbarAndInventory, 35, closed), 35);
    EXPECT_EQ(ResponseAddress(C::HotbarAndInventory, 36, closed), -1);
    EXPECT_EQ(ResponseAddress(C::Inventory, 0, closed), 9);
    EXPECT_EQ(ResponseAddress(C::Inventory, 26, closed), 35);
    EXPECT_EQ(ResponseAddress(C::Inventory, 35, closed), 35);
    EXPECT_EQ(ResponseAddress(C::Inventory, 36, closed), -1);
    EXPECT_EQ(ResponseAddress(C::Armor, 0, closed), inventory::kArmor0);
    EXPECT_EQ(ResponseAddress(C::Armor, 3, closed), inventory::kArmor0 + 3);
    EXPECT_EQ(ResponseAddress(C::Armor, 4, closed), -1);
    EXPECT_EQ(ResponseAddress(C::Armor, 255, closed), -1);
    EXPECT_EQ(ResponseAddress(C::Offhand, 0, closed), inventory::kOffhand);
    EXPECT_EQ(ResponseAddress(C::Offhand, 1, closed), inventory::kOffhand);
    EXPECT_EQ(ResponseAddress(C::Offhand, 2, closed), -1);
    EXPECT_EQ(ResponseAddress(C::Cursor, 0, closed), inventory::kCursor);
    EXPECT_EQ(ResponseAddress(C::Cursor, 1, closed), -1);
    EXPECT_EQ(ResponseAddress(C::CraftingInput, 27, closed), -1);
    EXPECT_EQ(ResponseAddress(C::CraftingInput, 28, closed), inventory::kCraft0);
    EXPECT_EQ(ResponseAddress(C::CraftingInput, 31, closed), inventory::kCraft0 + 3);
    EXPECT_EQ(ResponseAddress(C::CraftingInput, 32, closed), inventory::kWork0);
    EXPECT_EQ(ResponseAddress(C::CraftingInput, 40, closed), inventory::kWork0 + 8);
    EXPECT_EQ(ResponseAddress(C::CraftingInput, 41, closed), -1);
    EXPECT_EQ(ResponseAddress(C::CreativeOutput, 50, closed), inventory::kOutput);
    EXPECT_EQ(ResponseAddress(C::CraftingOutput, 50, closed), inventory::kOutput);
}

TEST(InventorySlots, OutputSourceFollowsTheCraft) {
    using C = proto::ContainerSlotType;
    using inventory::ResponseAddress;
    const inventory::ContainerState closed;
    const inventory::ContainerState chest{true, false, -1};
    const inventory::ContainerState horse{false, true, -1};
    using A = proto::ItemStackRequestActionsEntryTypeId;
    proto::ItemStackRequest request;
    request.requestId = -7;
    request.actions.emplace_back().typeId = A::CraftRecipe;
    request.actions.emplace_back().typeId = A::ResultsDeprecated;
    request.actions.emplace_back().typeId = A::Consume;
    const auto output = inventory::OutputSource(request, "Perlite");
    EXPECT_EQ(output.slotType.containerId, C::CraftingOutput);
    EXPECT_EQ(output.slot, 50);
    EXPECT_EQ(output.stackId, -7);
    EXPECT_FALSE(output.slotType.dynamicContainerId);
    EXPECT_EQ(inventory::OutputSource(request, "vanilla").slotType.containerId, C::CreativeOutput);
    request.actions.emplace_back().typeId = A::Place;
    EXPECT_EQ(inventory::OutputSource(request, "Perlite").slotType.containerId, C::CraftingOutput);
    request.actions.clear();
    request.actions.emplace_back().typeId = A::CraftCreative;
    EXPECT_EQ(inventory::OutputSource(request, "Perlite").slotType.containerId, C::CreativeOutput);

    for (const C type : {C::Container, C::Shulker, C::Barrel}) {
        EXPECT_EQ(ResponseAddress(type, 0, closed), -1);
        for (int slot = 0; slot < inventory::kChestCount; ++slot)
            EXPECT_EQ(ResponseAddress(type, slot, chest), inventory::kChest0 + slot);
        EXPECT_EQ(ResponseAddress(type, inventory::kChestCount, chest), -1);
    }
    EXPECT_EQ(ResponseAddress(C::HorseEquip, 0, closed), -1);
    EXPECT_EQ(ResponseAddress(C::HorseEquip, 0, horse), inventory::kHorse0);
    EXPECT_EQ(ResponseAddress(C::HorseEquip, 1, horse), inventory::kHorse0 + 1);
    EXPECT_EQ(ResponseAddress(C::HorseEquip, 2, horse), -1);
    for (int slot = 0; slot < inventory::kHorseCount - 2; ++slot)
        EXPECT_EQ(ResponseAddress(C::Container, slot, horse), inventory::kHorse0 + 2 + slot);
    EXPECT_EQ(ResponseAddress(C::Container, inventory::kHorseCount - 2, horse), -1);
}

TEST(InventorySlots, FurnaceSlots) {
    using C = proto::ContainerSlotType;
    using inventory::ResponseAddress;
    const inventory::ContainerState closed;
    const inventory::ContainerState chest{true, false, -1};
    const inventory::ContainerState shop{true, false, -1, 550};

    for (const C type : {C::FurnaceIngredient, C::BlastFurnaceIngredient, C::SmokerIngredient}) {
        EXPECT_EQ(ResponseAddress(type, 0, closed), -1);
        for (int kind = 0; kind < 3; ++kind) {
            const inventory::ContainerState furnace{false, false, kind};
            EXPECT_EQ(ResponseAddress(type, 0, furnace), inventory::kChest0);
            EXPECT_EQ(ResponseAddress(type, 1, furnace), -1);
            EXPECT_EQ(ResponseAddress(C::FurnaceFuel, 1, furnace), inventory::kChest0 + 1);
            EXPECT_EQ(ResponseAddress(C::FurnaceOutput, 2, furnace), inventory::kChest0 + 2);
            EXPECT_EQ(ResponseAddress(C::FurnaceFuel, 0, furnace), -1);
            EXPECT_EQ(ResponseAddress(C::FurnaceOutput, 0, furnace), -1);
        }
    }
    EXPECT_EQ(ResponseAddress(C::FurnaceFuel, 1, closed), -1);
    EXPECT_EQ(ResponseAddress(C::FurnaceOutput, 2, closed), -1);
    EXPECT_EQ(ResponseAddress(static_cast<C>(255), 0, chest), -1);
    EXPECT_EQ(ResponseAddress(C::Hotbar, -1, closed), -1);
    EXPECT_EQ(ResponseAddress(C::Hotbar, 256, closed), -1);
    EXPECT_EQ(ResponseAddress(C::VirtualContainer, 55, shop), inventory::kChest0 + 55);
    EXPECT_EQ(ResponseAddress(C::Container, 255, shop), inventory::kChest0 + 255);
    EXPECT_EQ(ResponseAddress(C::VirtualContainer, 256, shop), -1);
}

TEST(InventorySlots, ScreenSlotAddresses) {
    using inventory::ResponseAddress;

    using ui::SlotAddress;
    using ui::SlotPart;
    EXPECT_EQ(SlotAddress({SlotPart::Inventory, 0}), 0);
    EXPECT_EQ(SlotAddress({SlotPart::Inventory, 35}), 35);
    EXPECT_EQ(SlotAddress({SlotPart::Armor, 3}), inventory::kArmor0 + 3);
    EXPECT_EQ(SlotAddress({SlotPart::Offhand}), inventory::kOffhand);
    EXPECT_EQ(SlotAddress({SlotPart::Crafting, 3}), inventory::kCraft0 + 3);
    EXPECT_EQ(SlotAddress({SlotPart::Output}), inventory::kOutput);
    EXPECT_EQ(SlotAddress({SlotPart::Workbench, 8}), inventory::kWork0 + 8);
    EXPECT_EQ(SlotAddress({SlotPart::Horse, 16}), inventory::kHorse0 + 16);
    EXPECT_EQ(SlotAddress({SlotPart::Container, 549}), inventory::kChest0 + 549);
    // A pack may ask for slots that no window has.
    EXPECT_FALSE(SlotAddress({SlotPart::Inventory, 36}));
    EXPECT_FALSE(SlotAddress({SlotPart::Armor, 4}));
    EXPECT_FALSE(SlotAddress({SlotPart::Container, -1}));
    EXPECT_FALSE(SlotAddress({SlotPart::Container, 1024}));
    EXPECT_FALSE(ui::SlotOf(ui::ControlRef{ui::ControlKind::RecipeBook}));
    EXPECT_FALSE(ui::SlotOf({}));
}
