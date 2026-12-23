#include "client/screen/screens/inventory/windows/WindowDrawing.hpp"
#include "client/systems/multiplayer/java/GameSession.hpp"

#include "client/systems/i18n/Lang.hpp"
#include "client/systems/multiplayer/GameSession.hpp"
#include "client/ui/TextEdit.hpp"
#include "client/ui/TextFieldRuns.hpp"
#include "network/java/JavaWindows.hpp"

namespace perlin::ui {
    namespace {
        constexpr int maximumCost = 40;
        constexpr const char *green = "§a", *red = "§c";

        std::string CostText(int cost) {
            std::string text = i18n::TrOr("container.repair.cost", "Enchantment Cost: %1$s");
            for (const std::string_view placeholder : {"%1$s", "%s"})
                if (const size_t at = text.find(placeholder); at != std::string::npos)
                    return text.replace(at, placeholder.size(), std::to_string(cost));
            return text;
        }

        class AnvilWindow final : public InventoryWindow {
        public:
            glm::ivec2 SlotAt(SlotRef slot) const override {
                return {slot.index == 0 ? 26 : slot.index == 1 ? 75 : 133, 46};
            }
            void DrawBackground(SceneBuilder& b, const InventoryView&) const override {
                AddSprite(b, "ui_anvil.png", 0, 0, 176, 166, 0, 0);
            }
            void DrawContents(SceneBuilder& b, const InventoryView& view, glm::ivec2 panel) const override {
                const auto& java = view.java;
                DrawContainerSlots(b, view, panel, 3);
                DrawText(b, panel.x + 60, panel.y + 6, view.title);
                kit::Begin(b, static_cast<float>(panel.x + 59), static_cast<float>(panel.y + 20), 110, 16,
                           "af", {}, "3")
                    .target = ControlRef{ControlKind::AnvilName};
                AddSprite(b, "ui_anvil_field.png", 0, java.anvilEnabled ? 0 : 16, 110, 16, 0, 0);
                b.End();
                kit::Label(b, static_cast<float>(panel.x + 62), static_cast<float>(panel.y + 24), 0, "label",
                           TextFieldRuns(java.anvilText, java.anvilFocused), "4");
                if (const auto cost = Cost(java); !cost.empty())
                    // The colour code does not take any room.
                    DrawText(b, panel.x + 168 - static_cast<int>(cost.size() - 3) * 6, panel.y + 69, cost,
                             "4");
                if ((HasItem(view, 0) || HasItem(view, 1)) && !java.anvilHasOutput) {
                    kit::Begin(b, static_cast<float>(panel.x + 99), static_cast<float>(panel.y + 45), 28, 21,
                               {}, {}, "3");
                    AddSprite(b, "ui_anvil_error.png", 0, 0, 28, 21, 0, 0);
                    b.End();
                }
                DrawInventoryLabel(b, panel);
                DrawPlayerSlots(b, view, panel);
            }

            void PressAnywhere(const SceneTarget& target, GameSession& live) const override {
                java::Of(live).javaScreens.SetAnvilFocus(target ==
                                                         SceneTarget{ControlRef{ControlKind::AnvilName}});
            }
            bool Typing(const InventoryView& view) const override {
                return view.java.anvilFocused;
            }
            bool Type(const InputManager::Typed& typed, const InventoryView& view,
                      GameSession& live) const override {
                std::string text = view.java.anvilText;
                const TextLimits limits{.maxBytes = 120, .maxChars = 30, .accept = [](uint32_t c) {
                                            return java::AllowedChar(c);
                                        }};
                if (!TextEdit::Focused().Apply(typed, text, limits))
                    return false;
                java::Of(live).javaScreens.EditAnvilName(text);
                return true;
            }

        private:
            static bool HasItem(const InventoryView& view, int slot) {
                const HudItem* item = ItemAt(view, {SlotPart::Container, slot});
                return item && !item->Empty();
            }
            static std::string Cost(const session::JavaScreenView& java) {
                if (java.anvilCost <= 0)
                    return {};
                if (java.anvilCost >= maximumCost && !java.creative)
                    return red + i18n::TrOr("container.repair.expensive", "Too Expensive!");
                if (!java.anvilHasOutput)
                    return {};
                return (java.anvilCanTake ? green : red) + CostText(java.anvilCost);
            }
        };

        const AnvilWindow anvil;
    }

    const InventoryWindow& anvilWindow = anvil;
}
