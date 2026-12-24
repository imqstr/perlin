#include "client/screen/screens/inventory/windows/WindowDrawing.hpp"

namespace perlin::ui {
    namespace {
        void DrawCrafting(SceneBuilder& b, const InventoryView& view, glm::ivec2 panel, SlotPart grid,
                          int size) {
            for (int i = 0; i < size; ++i)
                DrawSlot(b, view, panel, {grid, i},
                         {.preview = &view.recipePreview[static_cast<size_t>(i + 1)]});
            DrawSlot(b, view, panel, {SlotPart::Output}, {.preview = &view.recipePreview[0]});
        }

        class PlayerWindow final : public InventoryWindow {
        public:
            explicit PlayerWindow(bool offhand) : offhand(offhand) {}

            Theme SceneTheme() const override {
                return Theme::Inventory;
            }
            glm::ivec2 SlotAt(SlotRef slot) const override {
                switch (slot.part) {
                case SlotPart::Armor:
                    return {7, 7 + slot.index * 18};
                case SlotPart::Offhand:
                    return {76, 61};
                case SlotPart::Crafting:
                    return {97 + slot.index % 2 * 18, 17 + slot.index / 2 * 18};
                default:
                    return {153, 27};
                }
            }
            void DrawBackground(SceneBuilder& b, const InventoryView&) const override {
                AddSprite(b, "ui_inventory.png", 0, 0, 176, 166, 0, 0);
            }
            void DrawContents(SceneBuilder& b, const InventoryView& view, glm::ivec2 panel) const override {
                DrawTitle(b, view, panel.x + 97, panel.y + 8);
                for (int i = 0; i < 4; ++i)
                    DrawSlot(b, view, panel, {SlotPart::Armor, i},
                             {.icon = "ui_slot_icons.png", .iconColumn = i});
                if (offhand)
                    DrawSlot(b, view, panel, {SlotPart::Offhand},
                             {.icon = "ui_slot_icons.png", .iconColumn = 4});
                DrawCrafting(b, view, panel, SlotPart::Crafting, 4);
                DrawPlayerSlots(b, view, panel);
            }
            bool ShowsPlayer() const override {
                return true;
            }
            int CraftingGrid() const override {
                return 2;
            }
            glm::ivec2 BookButton() const override {
                return {104, 61};
            }
            std::string PackScreen(const InventoryView&) const override {
                return "crafting.inventory_screen";
            }

        private:
            bool offhand;
        };

        class CraftingTableWindow final : public InventoryWindow {
        public:
            Theme SceneTheme() const override {
                return Theme::Inventory;
            }
            glm::ivec2 SlotAt(SlotRef slot) const override {
                if (slot.part == SlotPart::Output)
                    return {123, 34};
                return {29 + slot.index % 3 * 18, 16 + slot.index / 3 * 18};
            }
            void DrawBackground(SceneBuilder& b, const InventoryView&) const override {
                AddSprite(b, "ui_crafting_table.png", 0, 0, 176, 166, 0, 0);
            }
            void DrawContents(SceneBuilder& b, const InventoryView& view, glm::ivec2 panel) const override {
                DrawTitle(b, view, panel.x + 28, panel.y + 6);
                DrawCrafting(b, view, panel, SlotPart::Workbench, 9);
                DrawPlayerSlots(b, view, panel);
            }
            int CraftingGrid() const override {
                return 3;
            }
            glm::ivec2 BookButton() const override {
                return {5, 34};
            }
            std::string PackScreen(const InventoryView&) const override {
                return "crafting.crafting_screen";
            }
            std::optional<SlotRef> PackSlot(std::string_view collection, int index) const override {
                if (collection == "crafting_input_items" && index >= 0)
                    return SlotRef{SlotPart::Workbench, index};
                return InventoryWindow::PackSlot(collection, index);
            }
            int PackSlotCount(std::string_view collection, const InventoryView& view) const override {
                return collection == "crafting_input_items"
                           ? 9
                           : InventoryWindow::PackSlotCount(collection, view);
            }
        };

        const PlayerWindow player{true}, playerWithoutOffhand{false};
        const CraftingTableWindow workbench;
    }

    const InventoryWindow& playerWindow = player;
    const InventoryWindow& playerWindowWithoutOffhand = playerWithoutOffhand;
    const InventoryWindow& workbenchWindow = workbench;
}
