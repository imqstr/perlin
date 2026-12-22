#pragma once

#include "client/screen/screens/inventory/InventoryBookPolicy.hpp"
#include "client/systems/model/HudState.hpp"
#include "client/systems/multiplayer/InventorySlots.hpp"
#include "client/systems/multiplayer/session/Views.hpp"
#include "client/ui/Scene.hpp"
#include "network/java/JavaInventory.hpp"

#include <array>
#include <string>
#include <vector>

namespace perlin::ui {
    struct RecipeCard {
        HudItem out;
        bool craftable = false;
        int index = 0;
    };

    struct InventoryView {
        std::array<HudItem, 9> work;
        bool workbench = false;
        bool bookOpen = false;
        std::vector<RecipeCard> recipes;
        int bookPage = 0, bookPages = 1;
        std::string hoveredId;
        std::vector<HudEffect> effects;
        std::array<HudItem, 36> slots;
        std::array<HudItem, 4> armor;
        std::array<HudItem, 4> craft;
        HudItem offhand, output, cursor;
        int selectedHotbar = 0;
        int hovered = -1;
        float mouseX = 0, mouseY = 0;
        std::string title;
        bool horse = false;
        int horseChest = 0;
        std::array<HudItem, inventory::kHorseCount> horseItems;
        int chestRows = 0;
        int chestSlotCount = inventory::kChestCount;
        int furnace = -1;
        float cook = 0, burn = 0;
        std::vector<HudItem> chestItems = std::vector<HudItem>(inventory::kChestCount);
        bool virtualContainer = false;
        bool advancedTooltips = false;
        bool javaEdition = false;
        bool java1122 = false;
        bool java1201 = false;
        std::array<HudItem, 10> recipePreview;
        std::vector<std::string> lecternLines;
        int menuPage = 0;
        // A Java container drawn with its own layout (java::WindowKind), or -1.
        int javaKind = -1;
        session::JavaScreenView java;
    };

    inline bool SupportsCraftingBook(const InventoryView& view) {
        return SupportsCraftingBook(view.horse, view.chestRows, view.furnace);
    }
    inline bool CraftingBookOpen(const InventoryView& view) {
        return SupportsCraftingBook(view) && view.bookOpen;
    }

    constexpr int kMenuRows = 3;
    inline constexpr int kInvPanelW = 176;
    inline constexpr int kInvPanelH = 166;
    inline constexpr int kInvAddrArmor = inventory::kArmor0, kInvAddrOffhand = inventory::kOffhand,
                         kInvAddrCraft = inventory::kCraft0, kInvAddrOutput = inventory::kOutput,
                         kInvAddrWork = inventory::kWork0, kInvAddrHorse = inventory::kHorse0,
                         kInvAddrChest = inventory::kChest0;
    void InventorySlotPos(int addr, int& x, int& y, bool workbench = false, int chestRows = 0);
    int InventoryPanelH(const InventoryView& view);
    void AddEffectsPanel(SceneBuilder& builder, const std::vector<HudEffect>& effects, int x, int y,
                         int guiW);
    void BeginSlot(SceneBuilder& builder, const std::string& id, int x, int y);
    void AddSlotItem(SceneBuilder& builder, const HudItem& item, int countX, int countY);
    void EndSlot(SceneBuilder& builder);
    int InventoryPanelX(const InventoryView& view, int guiW);
    int InventoryPanelW(const InventoryView& view);
    // java::WindowKind values with their own layout.
    inline constexpr int kJavaHopper = static_cast<int>(java::WindowKind::Hopper),
                         kJavaDispenser = static_cast<int>(java::WindowKind::Dispenser),
                         kJavaBrewing = static_cast<int>(java::WindowKind::Brewing),
                         kJavaEnchanting = static_cast<int>(java::WindowKind::Enchanting),
                         kJavaAnvil = static_cast<int>(java::WindowKind::Anvil),
                         kJavaBeacon = static_cast<int>(java::WindowKind::Beacon),
                         kJavaVillager = static_cast<int>(java::WindowKind::Villager),
                         kJavaHorse = static_cast<int>(java::WindowKind::Horse);
    inline constexpr int kBookCols = 5, kBookRows = 4;

    struct InventoryCloseButton {
        static constexpr int size = 24;
        int x, y = 6;
        explicit InventoryCloseButton(int guiW) : x(guiW - size - 6) {}
        bool Contains(float px, float py) const {
            return px >= x && px < x + size && py >= y && py < y + size;
        }
    };
    SceneDoc WithInventoryClose(SceneDoc doc, int guiW);
    SceneDoc BuildInventoryScreen(const InventoryView& view, int guiW, int guiH);
    void AddInventoryCursor(SceneBuilder& builder, const InventoryView& view);
    void AddInventoryTooltip(SceneBuilder& builder, const InventoryView& view, int guiW, int guiH);
    int InventoryAddrFromId(const std::string& id);
}
