#pragma once

#include "client/screen/screens/inventory/SlotAddress.hpp"
#include "client/systems/model/HudState.hpp"
#include "client/systems/multiplayer/session/Views.hpp"
#include "client/ui/Scene.hpp"

#include <glm/glm.hpp>

#include <array>
#include <cmath>
#include <string>
#include <vector>

namespace perlin::ui {
    class InventoryWindow;
    extern const InventoryWindow& playerWindow;

    struct RecipeCard {
        HudItem out;
        bool craftable = false;
        int index = 0;
        bool operator==(const RecipeCard&) const = default;
    };

    struct EffectRow {
        std::string texture, name, time;
        bool ambient = false;
        bool operator==(const EffectRow&) const = default;
    };
    std::vector<EffectRow> EffectRows(const std::vector<HudEffect>& effects);

    // Two states that draw the same pixels are equal.
    struct FurnaceState {
        float cook = 0, burn = 0;

        int Arrow() const {
            return static_cast<int>(std::floor(cook * 24.0f));
        }
        int Flame() const {
            return static_cast<int>(std::ceil(burn * 13.0f));
        }
        bool operator==(const FurnaceState& other) const {
            return Arrow() == other.Arrow() && Flame() == other.Flame();
        }
    };

    // Everything an inventory window shows. The screen is drawn again when this value changes.
    struct InventoryView {
        const InventoryWindow* window = &playerWindow;
        std::string title;
        SceneHit hovered;

        std::array<HudItem, inventory::kInventoryCount> slots;
        std::array<HudItem, 4> armor, craft;
        std::array<HudItem, 9> work;
        std::array<HudItem, inventory::kHorseCount> horseItems;
        int horseChest = 0;
        std::vector<HudItem> chestItems;
        int chestRows = 0;
        std::string chestScreen;
        bool virtualContainer = false;
        HudItem offhand, output, cursor;

        FurnaceState furnace;
        session::JavaScreenView java;
        int menuPage = 0;
        std::vector<std::string> lecternLines;

        bool bookOpen = false;
        std::vector<RecipeCard> recipes;
        int bookPage = 0, bookPages = 1;
        std::array<HudItem, 10> recipePreview;

        std::vector<EffectRow> effects;
        std::vector<int> dialFrames;
        bool advancedTooltips = false;
        bool javaTooltips = false;

        bool operator==(const InventoryView&) const = default;
    };

    // The item in a slot, or nullptr for a slot that this window does not have.
    HudItem* ItemAt(InventoryView& view, SlotRef slot);
    const HudItem* ItemAt(const InventoryView& view, SlotRef slot);

    inline constexpr int kInvPanelW = 176;
    inline constexpr int kInvPanelH = 166;

    struct InventoryPanel {
        int x, y, w, h;
        InventoryPanel(const InventoryView& view, int guiW, int guiH);
        bool Contains(float px, float py) const {
            return px >= x && py >= y && px <= x + w && py <= y + h;
        }
    };

    void AddEffectsPanel(SceneBuilder& builder, const std::vector<EffectRow>& effects, int x, int y,
                         int guiW);
    void BeginSlot(SceneBuilder& builder, SceneTarget target, int x, int y);
    void AddSlotItem(SceneBuilder& builder, const HudItem& item, int countX, int countY);
    void EndSlot(SceneBuilder& builder);

    struct InventoryCloseButton {
        static constexpr int size = 24;
        int x, y = 6;
        explicit InventoryCloseButton(int guiW) : x(guiW - size - 6) {}
        bool Contains(float px, float py) const {
            return px >= x && px < x + size && py >= y && py < y + size;
        }
    };
    SceneDoc WithInventoryClose(SceneDoc doc, int guiW);
    SceneDoc BuildInventoryScreen(const InventoryView& view, glm::vec2 pointer, int guiW, int guiH);
    void AddInventoryCursor(SceneBuilder& builder, const HudItem& stack, glm::vec2 pointer);
    void AddInventoryTooltip(SceneBuilder& builder, const InventoryView& view, glm::vec2 pointer, int guiW,
                             int guiH);
}
