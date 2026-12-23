#include "client/screen/screens/inventory/windows/WindowDrawing.hpp"
#include "client/systems/multiplayer/java/GameSession.hpp"

#include "client/systems/multiplayer/GameSession.hpp"

namespace perlin::ui {
    namespace {
        constexpr int options = 3, firstClue = 4;

        class EnchantingWindow final : public InventoryWindow {
        public:
            glm::ivec2 SlotAt(SlotRef slot) const override {
                return {slot.index == 0 ? 14 : 34, 46};
            }
            void DrawBackground(SceneBuilder& b, const InventoryView&) const override {
                AddSprite(b, "ui_enchanting.png", 0, 0, 176, 166, 0, 0);
            }
            void DrawContents(SceneBuilder& b, const InventoryView& view, glm::ivec2 panel) const override {
                DrawContainerSlots(b, view, panel, 2);
                DrawText(b, panel.x + 12, panel.y + 5, view.title);
                for (int i = 0; i < options; ++i) {
                    const int level = view.java.property[static_cast<size_t>(i)];
                    const bool affordable = view.java.enchantOk[static_cast<size_t>(i)];
                    kit::Begin(b, static_cast<float>(panel.x + 60), static_cast<float>(panel.y + 14 + 19 * i),
                               108, 19, "eb", {}, "3")
                        .target = ControlRef{ControlKind::Enchantment, i};
                    AddSprite(b, "ui_ench_slots.png", 0, level > 0 && affordable ? 0 : 19, 108, 19, 0, 0);
                    if (level > 0) {
                        AddSprite(b, "ui_ench_levels.png", (affordable ? 0 : 48) + 16 * i, 0, 16, 16, 1, 1);
                        const std::string number = std::to_string(level);
                        DrawText(b, 106 - static_cast<int>(number.size()) * 6, 9,
                                 (affordable ? "§a" : "§2") + number, "4");
                    }
                    b.End();
                }
                DrawInventoryLabel(b, panel);
                DrawPlayerSlots(b, view, panel);
            }

            std::vector<TooltipLine> Tooltip(ControlRef control, const InventoryView& view) const override {
                const auto& java = view.java;
                const auto option = static_cast<size_t>(control.index);
                const int level = java.property[option], clue = java.property[firstClue + option];
                if (level <= 0 || clue < 0)
                    return {};
                std::vector<TooltipLine> lines{
                    {"§o" + JavaEnchantmentName(clue & 255, (clue & 0xFF00) >> 8) + " . . . ?", 0xFFFFFF,
                     true}};
                if (java.creative)
                    return lines;
                lines.push_back({"", 0xFFFFFF, false});
                if (java.xpLevel < level) {
                    lines.push_back({"Level Requirement: " + std::to_string(level), 0xFF5555, false});
                    return lines;
                }
                const int cost = control.index + 1;
                const HudItem* lapis = ItemAt(view, {SlotPart::Container, 1});
                const bool enough = lapis && !lapis->Empty() && lapis->count >= cost;
                lines.push_back(
                    {std::to_string(cost) + " Lapis Lazuli", enough ? 0xAAAAAAu : 0xFF5555u, false});
                lines.push_back(
                    {std::to_string(cost) + (cost == 1 ? " Enchantment Level" : " Enchantment Levels"),
                     0xAAAAAA, false});
                return lines;
            }
            void Press(ControlRef control, const WindowPress& press) const override {
                if (control.kind == ControlKind::Enchantment)
                    java::Of(press.live).javaScreens.Enchant(control.index);
            }
        };

        const EnchantingWindow enchanting;
    }

    const InventoryWindow& enchantingWindow = enchanting;
}
