#include "client/screen/screens/inventory/windows/WindowDrawing.hpp"

#include <array>

namespace perlin::ui {
    namespace {
        constexpr std::array<glm::ivec2, 5> slotPositions{
            {{55, 50}, {78, 57}, {101, 50}, {78, 16}, {16, 16}}};
        constexpr int bottlesAndIngredient = 4, fuelSlot = 4;
        constexpr float brewTicks = 400.0f;

        class BrewingWindow final : public InventoryWindow {
        public:
            explicit BrewingWindow(bool fuel) : fuel(fuel) {}

            glm::ivec2 SlotAt(SlotRef slot) const override {
                return slotPositions[static_cast<size_t>(slot.index)];
            }
            void DrawBackground(SceneBuilder& b, const InventoryView&) const override {
                AddSprite(b, "ui_brewing.png", 0, 0, 176, 166, 0, 0);
            }
            void DrawContents(SceneBuilder& b, const InventoryView& view, glm::ivec2 panel) const override {
                DrawContainerSlots(b, view, panel, bottlesAndIngredient);
                if (fuel)
                    DrawSlot(b, view, panel, {SlotPart::Container, fuelSlot}, {.framed = true});
                const int brew = view.java.property[0];
                const int bubbles =
                    brew > 0 ? static_cast<int>(28.0f * (1.0f - static_cast<float>(brew) / brewTicks)) : 0;
                if (bubbles > 0) {
                    kit::Begin(b, static_cast<float>(panel.x + 97), static_cast<float>(panel.y + 16), 9,
                               static_cast<float>(bubbles), {}, {}, "3");
                    AddSprite(b, "ui_brew_progress.png", 0, 0, 9, bubbles, 0, 0);
                    b.End();
                }
                DrawText(b, panel.x + 88 - static_cast<int>(view.title.size()) * 3, panel.y + 6, view.title);
                DrawInventoryLabel(b, panel);
                DrawPlayerSlots(b, view, panel);
            }

        private:
            bool fuel;
        };

        const BrewingWindow brewing{true}, brewingWithoutFuel{false};
    }

    const InventoryWindow& brewingWindow = brewing;
    const InventoryWindow& brewingWindowWithoutFuel = brewingWithoutFuel;
}
