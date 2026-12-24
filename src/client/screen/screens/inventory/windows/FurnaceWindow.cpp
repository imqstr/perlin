#include "client/screen/screens/inventory/windows/WindowDrawing.hpp"

namespace perlin::ui {
    namespace {
        std::optional<int> FurnaceSlot(std::string_view collection) {
            if (collection.ends_with("_ingredient_items"))
                return 0;
            if (collection.ends_with("_fuel_items"))
                return 1;
            if (collection.ends_with("_output_items") && collection != "crafting_output_items")
                return 2;
            return std::nullopt;
        }

        class FurnaceWindow final : public InventoryWindow {
        public:
            FurnaceWindow(const char* background, const char* packScreen)
                : background(background), packScreen(packScreen) {}

            Theme SceneTheme() const override {
                return Theme::Inventory;
            }
            glm::ivec2 SlotAt(SlotRef slot) const override {
                return slot.index == 0   ? glm::ivec2(55, 16)
                       : slot.index == 1 ? glm::ivec2(55, 52)
                                         : glm::ivec2(115, 34);
            }
            void DrawBackground(SceneBuilder& b, const InventoryView&) const override {
                AddSprite(b, background, 0, 0, 176, 166, 0, 0);
            }
            void DrawContents(SceneBuilder& b, const InventoryView& view, glm::ivec2 panel) const override {
                DrawTitle(b, view, panel.x + 88 - static_cast<int>(view.title.size()) * 3, panel.y + 6);
                DrawContainerSlots(b, view, panel, 3);
                if (const int flame = view.furnace.Flame(); flame > 0) {
                    kit::Begin(b, static_cast<float>(panel.x + 56),
                               static_cast<float>(panel.y + 36 + 14 - flame), 14, static_cast<float>(flame),
                               {}, {}, "3");
                    AddSprite(b, "ui_furnace_progress.png", 0, 14 - flame, 14, flame, 0, 0);
                    b.End();
                }
                if (const int arrow = view.furnace.Arrow(); arrow > 0) {
                    kit::Begin(b, static_cast<float>(panel.x + 79), static_cast<float>(panel.y + 34),
                               static_cast<float>(arrow), 16, {}, {}, "3");
                    AddSprite(b, "ui_furnace_progress.png", 0, 14, arrow, 16, 0, 0);
                    b.End();
                }
                DrawInventoryLabel(b, panel);
                DrawPlayerSlots(b, view, panel);
            }
            std::string PackScreen(const InventoryView&) const override {
                return packScreen;
            }
            std::optional<SlotRef> PackSlot(std::string_view collection, int index) const override {
                if (const auto slot = FurnaceSlot(collection); slot && index >= 0)
                    return SlotRef{SlotPart::Container, *slot};
                return InventoryWindow::PackSlot(collection, index);
            }
            int PackSlotCount(std::string_view collection, const InventoryView& view) const override {
                return FurnaceSlot(collection) ? 1 : InventoryWindow::PackSlotCount(collection, view);
            }

        private:
            const char* background;
            const char* packScreen;
        };

        const FurnaceWindow furnace{"ui_furnace.png", "furnace.furnace_screen"};
        const FurnaceWindow blastFurnace{"ui_blast_furnace.png", "blast_furnace.blast_furnace_screen"};
        const FurnaceWindow smoker{"ui_smoker.png", "smoker.smoker_screen"};
    }

    const InventoryWindow& furnaceWindow = furnace;
    const InventoryWindow& blastFurnaceWindow = blastFurnace;
    const InventoryWindow& smokerWindow = smoker;
}
