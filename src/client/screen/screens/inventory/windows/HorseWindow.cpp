#include "client/screen/screens/inventory/windows/WindowDrawing.hpp"

#include <algorithm>

namespace perlin::ui {
    namespace {
        bool IsChest(std::string_view collection) {
            return collection == "container_items" || collection == "virtual_container_items";
        }

        class HorseWindow final : public InventoryWindow {
        public:
            Theme SceneTheme() const override {
                return Theme::Inventory;
            }
            glm::ivec2 SlotAt(SlotRef slot) const override {
                return HorseSlotAt(slot.index);
            }
            void DrawBackground(SceneBuilder& b, const InventoryView&) const override {
                AddSprite(b, "ui_horse.png", 0, 0, 176, 166, 0, 0);
            }
            void DrawContents(SceneBuilder& b, const InventoryView& view, glm::ivec2 panel) const override {
                DrawTitle(b, view, panel.x + 8, panel.y + 6, "entity.minecraft.horse");
                for (int i = 0; i < inventory::kHorseEquipmentCount; ++i)
                    DrawSlot(b, view, panel, {SlotPart::Horse, i},
                             {.framed = true, .icon = "ui_horse_icons.png", .iconColumn = i});
                if (view.horseChest > 0) {
                    kit::Begin(b, static_cast<float>(panel.x + 79), static_cast<float>(panel.y + 17), 90, 54,
                               {}, {}, "1");
                    AddSprite(b, "ui_horse_chest.png", 0, 0, 90, 54, 0, 0);
                    b.End();
                    for (int i = 0; i < std::min(view.horseChest, 15); ++i)
                        DrawSlot(b, view, panel, {SlotPart::Horse, inventory::kHorseEquipmentCount + i});
                }
                DrawInventoryLabel(b, panel);
                DrawPlayerSlots(b, view, panel);
            }
            std::string PackScreen(const InventoryView&) const override {
                return "horse.horse_screen";
            }
            std::optional<SlotRef> PackSlot(std::string_view collection, int index) const override {
                if (IsChest(collection) && index >= 0)
                    return SlotRef{SlotPart::Horse, inventory::kHorseEquipmentCount + index};
                return InventoryWindow::PackSlot(collection, index);
            }
            int PackSlotCount(std::string_view collection, const InventoryView& view) const override {
                return IsChest(collection) ? view.horseChest
                                           : InventoryWindow::PackSlotCount(collection, view);
            }
        };

        class JavaHorseWindow final : public InventoryWindow {
        public:
            glm::ivec2 SlotAt(SlotRef slot) const override {
                return HorseSlotAt(slot.index);
            }
            void DrawBackground(SceneBuilder& b, const InventoryView&) const override {
                AddSprite(b, "ui_horse.png", 0, 0, 176, 166, 0, 0);
            }
            void DrawContents(SceneBuilder& b, const InventoryView& view, glm::ivec2 panel) const override {
                const int slots =
                    view.java.horseChest ? inventory::kHorseCount : inventory::kHorseEquipmentCount;
                for (int i = 0; i < slots; ++i)
                    if (i != 1 || view.java.horseArmor)
                        DrawSlot(b, view, panel, {SlotPart::Container, i});
                DrawText(b, panel.x + 8, panel.y + 6, view.title);
                DrawInventoryLabel(b, panel);
                DrawPlayerSlots(b, view, panel);
            }
        };

        const HorseWindow horse;
        const JavaHorseWindow javaHorse;
    }

    const InventoryWindow& horseWindow = horse;
    const InventoryWindow& javaHorseWindow = javaHorse;
}
