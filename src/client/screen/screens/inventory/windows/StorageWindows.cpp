#include "client/screen/screens/inventory/windows/WindowDrawing.hpp"

#include <algorithm>

namespace perlin::ui {
    namespace {
        class ChestWindow final : public InventoryWindow {
        public:
            glm::ivec2 Size(const InventoryView& view) const override {
                return {kInvPanelW, 114 + view.chestRows * 18};
            }
            glm::ivec2 PlayerRows(const InventoryView& view) const override {
                return {7, 30 + view.chestRows * 18};
            }
            glm::ivec2 SlotAt(SlotRef slot) const override {
                return {7 + slot.index % 9 * 18, 17 + slot.index / 9 * 18};
            }
            void DrawBackground(SceneBuilder& b, const InventoryView& view) const override {
                const int top = 17 + view.chestRows * 18;
                AddSprite(b, "ui_chest.png", 0, 0, 176, top, 0, 0);
                AddSprite(b, "ui_chest.png", 0, 126, 176, 96, 0, top);
            }
            void DrawContents(SceneBuilder& b, const InventoryView& view, glm::ivec2 panel) const override {
                DrawTitle(b, view, panel.x + 8, panel.y + 6);
                DrawContainerSlots(b, view, panel,
                                   std::min(view.chestRows * 9, static_cast<int>(view.chestItems.size())));
                DrawInventoryLabel(b, panel, 20 + view.chestRows * 18);
                DrawPlayerSlots(b, view, panel);
            }
            std::string PackScreen(const InventoryView& view) const override {
                return view.chestScreen;
            }
        };

        // Windows that only show their slots.
        class GridWindow final : public InventoryWindow {
        public:
            struct Layout {
                const char* background;
                int height, slots, columns;
                glm::ivec2 first;
                int playerRow, inventoryLabel;
            };
            explicit GridWindow(const Layout& layout) : layout(layout) {}

            glm::ivec2 Size(const InventoryView&) const override {
                return {kInvPanelW, layout.height};
            }
            glm::ivec2 PlayerRows(const InventoryView&) const override {
                return {7, layout.playerRow};
            }
            glm::ivec2 SlotAt(SlotRef slot) const override {
                return layout.first +
                       glm::ivec2(slot.index % layout.columns * 18, slot.index / layout.columns * 18);
            }
            void DrawBackground(SceneBuilder& b, const InventoryView&) const override {
                AddSprite(b, layout.background, 0, 0, kInvPanelW, layout.height, 0, 0);
            }
            void DrawContents(SceneBuilder& b, const InventoryView& view, glm::ivec2 panel) const override {
                DrawContainerSlots(b, view, panel, layout.slots);
                DrawText(b, panel.x + 8, panel.y + 6, view.title);
                DrawInventoryLabel(b, panel, layout.inventoryLabel);
                DrawPlayerSlots(b, view, panel);
            }

        private:
            Layout layout;
        };

        const ChestWindow chest;
        const GridWindow hopper{{.background = "ui_hopper.png",
                                 .height = 133,
                                 .slots = 5,
                                 .columns = 5,
                                 .first = {43, 19},
                                 .playerRow = 50,
                                 .inventoryLabel = 40}};
        const GridWindow dispenser{{.background = "ui_dispenser.png",
                                    .height = 166,
                                    .slots = 9,
                                    .columns = 3,
                                    .first = {61, 16},
                                    .playerRow = 83,
                                    .inventoryLabel = 72}};
    }

    const InventoryWindow& chestWindow = chest;
    const InventoryWindow& hopperWindow = hopper;
    const InventoryWindow& dispenserWindow = dispenser;
}
