#include "client/screen/screens/inventory/windows/WindowDrawing.hpp"

#include "client/systems/config/UiExperiments.hpp"
#include "client/systems/i18n/Lang.hpp"

namespace perlin::ui {
    std::optional<SlotRef> InventoryWindow::PackSlot(std::string_view collection, int index) const {
        if (index < 0)
            return std::nullopt;
        if (collection == "container_items" || collection == "virtual_container_items")
            return SlotRef{SlotPart::Container, index};
        if (collection == "inventory_items")
            return SlotRef{SlotPart::Inventory, inventory::kHotbarCount + index};
        if (collection == "hotbar_items" || collection == "combined_hotbar_and_inventory_items")
            return SlotRef{SlotPart::Inventory, index};
        if (collection == "armor_items")
            return SlotRef{SlotPart::Armor, index};
        if (collection == "offhand_items" && index == 0)
            return SlotRef{SlotPart::Offhand};
        if (collection == "crafting_input_items")
            return SlotRef{SlotPart::Crafting, index};
        if (collection == "crafting_output_items" && index == 0)
            return SlotRef{SlotPart::Output};
        if (collection == "horse_equip_items")
            return SlotRef{SlotPart::Horse, index};
        return std::nullopt;
    }

    int InventoryWindow::PackSlotCount(std::string_view collection, const InventoryView& view) const {
        if (collection == "container_items" || collection == "virtual_container_items")
            return static_cast<int>(view.chestItems.size());
        if (collection == "inventory_items")
            return inventory::kMainCount;
        if (collection == "hotbar_items")
            return inventory::kHotbarCount;
        if (collection == "combined_hotbar_and_inventory_items")
            return inventory::kInventoryCount;
        if (collection == "armor_items" || collection == "crafting_input_items")
            return 4;
        if (collection == "horse_equip_items")
            return inventory::kHorseEquipmentCount;
        if (collection == "offhand_items" || collection == "crafting_output_items")
            return 1;
        return 0;
    }

    void DrawSlot(SceneBuilder& b, const InventoryView& view, glm::ivec2 panel, SlotRef slot,
                  const SlotArt& art) {
        const HudItem* found = ItemAt(view, slot);
        const HudItem item = found ? *found : HudItem{};
        glm::ivec2 at = panel;
        if (slot.part == SlotPart::Inventory) {
            const int column = slot.index % 9, row = slot.index / 9;
            // Three rows of 18 and a gap of 4 separate the hotbar from the first main row.
            at += view.window->PlayerRows(view) + glm::ivec2(column * 18, row == 0 ? 58 : (row - 1) * 18);
        } else {
            at += view.window->SlotAt(slot);
        }
        BeginSlot(b, slot, at.x, at.y);
        if (art.framed)
            AddSprite(b, "ui_horse_slot.png", 0, 0, 18, 18, 0, 0);
        if (art.icon && item.Empty())
            AddSprite(b, art.icon, art.iconColumn * 16, 0, 16, 16, 1, 1);
        if (art.preview && !art.preview->Empty() && item.Empty()) {
            kit::Rect(b, 1, 1, 16, 16, "#ff000030", "3");
            AddSlotItem(b, *art.preview, -1, 10);
            kit::Rect(b, 1, 1, 16, 16, "#ffffff30", "5");
        } else {
            AddSlotItem(b, item, -1, 10);
        }
        EndSlot(b);
    }

    void DrawContainerSlots(SceneBuilder& b, const InventoryView& view, glm::ivec2 panel, int count) {
        for (int i = 0; i < count; ++i)
            DrawSlot(b, view, panel, {SlotPart::Container, i});
    }

    void DrawPlayerSlots(SceneBuilder& b, const InventoryView& view, glm::ivec2 panel, bool framed) {
        for (int i = 0; i < inventory::kInventoryCount; ++i)
            DrawSlot(b, view, panel, {SlotPart::Inventory, i}, {.framed = framed});
    }

    void DrawText(SceneBuilder& b, int x, int y, const std::string& formatted, const std::string& z) {
        kit::Label(b, static_cast<float>(x), static_cast<float>(y), 0, "label", kit::Formatted(formatted), z);
    }

    void DrawTitle(SceneBuilder& b, const InventoryView& view, int x, int y, const char* fallback) {
        DrawText(b, x, y, view.title.empty() ? i18n::Tr(fallback) : view.title);
    }

    void DrawInventoryLabel(SceneBuilder& b, glm::ivec2 panel, int y) {
        kit::Label(b, static_cast<float>(panel.x + 8), static_cast<float>(panel.y + y), 0, "label",
                   kit::Plain(i18n::Tr("container.inventory")), "3");
    }

    void DrawMenuButton(SceneBuilder& b, int x, int y, int width, ControlRef control,
                        const std::string& label, bool selected) {
        if (UiExperiments()) {
            auto& button = kit::Button(b, {}, x, y, width, kit::Plain(label));
            button.target = control;
            button.h = 14;
            if (selected)
                button.cls += " on";
            return;
        }
        kit::Begin(b, x, y, width, 14, "slot", {}, "5").target = control;
        kit::Rect(b, 0, 0, width, 14, "#454545", "1");
        kit::Rect(b, 1, 1, width - 2, 12, selected ? "#afdc92" : "#dedede", "2");
        kit::Label(b, 3, 3, 0, "label", kit::Plain(label), "3");
        kit::Box(b, 1, 1, width - 2, 12, "hl", {}, "4");
        b.End();
    }

    void DrawPageArrow(SceneBuilder& b, int x, int y, ControlRef control, bool next) {
        const int source = next ? 24 : 0;
        kit::Begin(b, static_cast<float>(x), static_cast<float>(y), 12, 17, "pg", {}, "6").target = control;
        AddSprite(b, "ui_recipe_pages.png", source, 0, 12, 17, 0, 0);
        kit::Begin(b, 0, 0, 0, 0, "ph");
        AddSprite(b, "ui_recipe_pages.png", source + 12, 0, 12, 17, 0, 0);
        b.End();
        b.End();
    }
}
