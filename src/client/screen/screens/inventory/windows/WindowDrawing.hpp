#pragma once
#include "client/screen/screens/inventory/windows/InventoryWindow.hpp"
#include "client/ui/SceneKit.hpp"
#include "client/ui/UiSprite.hpp"

namespace perlin::ui {
    struct SlotArt {
        bool framed = false;
        const char* icon = nullptr; // shown while the slot is empty
        int iconColumn = 0;
        const HudItem* preview = nullptr;
    };

    void DrawSlot(SceneBuilder& b, const InventoryView& view, glm::ivec2 panel, SlotRef slot,
                  const SlotArt& art = {});
    void DrawContainerSlots(SceneBuilder& b, const InventoryView& view, glm::ivec2 panel, int count);
    void DrawPlayerSlots(SceneBuilder& b, const InventoryView& view, glm::ivec2 panel, bool framed = false);
    void DrawText(SceneBuilder& b, int x, int y, const std::string& formatted, const std::string& z = "3");
    void DrawTitle(SceneBuilder& b, const InventoryView& view, int x, int y,
                   const char* fallback = "container.crafting");
    void DrawInventoryLabel(SceneBuilder& b, glm::ivec2 panel, int y = 72);
    void DrawMenuButton(SceneBuilder& b, int x, int y, int width, ControlRef control,
                        const std::string& label, bool selected = false);
    // A page arrow of the recipe book artwork, which has a second image for the pointer.
    void DrawPageArrow(SceneBuilder& b, int x, int y, ControlRef control, bool next);

    constexpr glm::ivec2 HorseSlotAt(int index) {
        if (index < 2)
            return {7, 17 + index * 18};
        return {79 + ((index - 2) % 5) * 18, 17 + ((index - 2) / 5) * 18};
    }
}
