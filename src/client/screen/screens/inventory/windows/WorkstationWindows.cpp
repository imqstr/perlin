#include "client/screen/screens/inventory/windows/WindowDrawing.hpp"
#include "client/systems/multiplayer/java/GameSession.hpp"

#include "client/systems/i18n/Lang.hpp"
#include "client/systems/multiplayer/GameSession.hpp"

#include <algorithm>
#include <cctype>

namespace perlin::ui {
    namespace {
        constexpr int choiceRows = 3;
        constexpr size_t longestLabel = 13;

        enum MenuPacket { PreviousPagePacket = 1, NextPagePacket = 2, TakeBookPacket = 3 };

        void DrawPlainPanel(SceneBuilder& b, const char* color) {
            kit::Rect(b, 0, 0, kInvPanelW, kInvPanelH, "#161616");
            kit::Rect(b, 1, 1, kInvPanelW - 2, kInvPanelH - 2, "#ffffff");
            kit::Rect(b, 3, 3, kInvPanelW - 4, kInvPanelH - 4, "#555555");
            kit::Rect(b, 3, 3, kInvPanelW - 6, kInvPanelH - 6, color);
        }

        std::string ChoiceLabel(const java::v763::MenuChoice& choice) {
            auto name = choice.label;
            if (name.starts_with("minecraft:"))
                name.erase(0, 10);
            const auto key = "block.minecraft." + name;
            if (i18n::Lang::Get().Has(key))
                return i18n::Tr(key);
            std::ranges::replace(name, '_', ' ');
            if (!name.empty())
                name.front() = static_cast<char>(std::toupper(static_cast<unsigned char>(name.front())));
            return name;
        }

        std::string Shortened(std::string label) {
            if (label.size() <= longestLabel)
                return label;
            size_t length = longestLabel - 2;
            while (length && (static_cast<unsigned char>(label[length]) & 0xc0) == 0x80)
                --length;
            return label.substr(0, length) + "..";
        }

        class ChoiceWindow final : public InventoryWindow {
        public:
            explicit ChoiceWindow(java::WindowKind kind) : kind(kind) {}

            glm::ivec2 SlotAt(SlotRef slot) const override {
                const auto [left, top] =
                    java::WorkstationFor(kind)->positions[static_cast<size_t>(slot.index)];
                return {left - 1, top - 1};
            }
            void DrawBackground(SceneBuilder& b, const InventoryView&) const override {
                DrawPlainPanel(b, "#c6c6c6");
            }
            void DrawContents(SceneBuilder& b, const InventoryView& view, glm::ivec2 panel) const override {
                DrawChoices(b, view, panel);
                for (int i = 0; i < java::WorkstationFor(kind)->slots; ++i)
                    DrawSlot(b, view, panel, {SlotPart::Container, i}, {.framed = true});
                DrawText(b, panel.x + 8, panel.y + 6, view.title);
                DrawInventoryLabel(b, panel);
                DrawPlayerSlots(b, view, panel, true);
            }

            std::vector<TooltipLine> Tooltip(ControlRef control, const InventoryView& view) const override {
                const auto* choice = Choice(control, view);
                return choice ? std::vector<TooltipLine>{{ChoiceLabel(*choice), 0xffffff, false}}
                              : std::vector<TooltipLine>{};
            }
            void Press(ControlRef control, const WindowPress& press) const override {
                if (!press.left)
                    return;
                if (control.kind == ControlKind::PreviousChoices)
                    --press.menuPage;
                else if (control.kind == ControlKind::NextChoices)
                    ++press.menuPage;
                else if (const auto* choice = Choice(control, press.view))
                    java::Of(press.live)
                        .javaScreens.MenuButton(press.view.java.window, control.index, choice->id);
            }
            int MenuPages(const InventoryView& view) const override {
                const int last = std::max(0, static_cast<int>(view.java.controls.choices.size()) - 1);
                return last / choiceRows + 1;
            }

        private:
            static const java::v763::MenuChoice* Choice(ControlRef control, const InventoryView& view) {
                const auto& choices = view.java.controls.choices;
                if (control.kind != ControlKind::MenuChoice ||
                    static_cast<size_t>(control.index) >= choices.size())
                    return nullptr;
                return &choices[static_cast<size_t>(control.index)];
            }
            static void DrawChoices(SceneBuilder& b, const InventoryView& view, glm::ivec2 panel) {
                const auto& choices = view.java.controls.choices;
                const int count = static_cast<int>(choices.size());
                const int first = view.menuPage * choiceRows, end = std::min(first + choiceRows, count);
                for (int i = first; i < end; ++i)
                    DrawMenuButton(
                        b, panel.x + 51, panel.y + 20 + (i - first) * 15, 86, {ControlKind::MenuChoice, i},
                        Shortened(ChoiceLabel(choices[static_cast<size_t>(i)])), view.java.property[0] == i);
                if (first > 0)
                    DrawMenuButton(b, panel.x + 139, panel.y + 16, 14, {ControlKind::PreviousChoices}, "<");
                if (end < count)
                    DrawMenuButton(b, panel.x + 154, panel.y + 16, 14, {ControlKind::NextChoices}, ">");
            }

            java::WindowKind kind;
        };

        class LecternWindow final : public InventoryWindow {
        public:
            glm::ivec2 SlotAt(SlotRef) const override {
                return {};
            }
            void DrawBackground(SceneBuilder& b, const InventoryView&) const override {
                DrawPlainPanel(b, "#f6e8c5");
            }
            void DrawContents(SceneBuilder& b, const InventoryView& view, glm::ivec2 panel) const override {
                const auto& controls = view.java.controls;
                const int page = view.java.property[0];
                if (controls.pages > 0)
                    kit::Label(
                        b, static_cast<float>(panel.x + 112), static_cast<float>(panel.y + 8), 0, "label",
                        kit::Plain(std::to_string(page + 1) + " / " + std::to_string(controls.pages)), "3");
                int y = 20;
                for (const auto& line : view.lecternLines) {
                    if (y + 9 > 140)
                        break;
                    DrawText(b, panel.x + 14, panel.y + y, line);
                    y += 9;
                }
                if (page > 0)
                    DrawMenuButton(b, panel.x + 12, panel.y + 144, 14, {ControlKind::PreviousPage}, "<");
                if (page + 1 < controls.pages)
                    DrawMenuButton(b, panel.x + 150, panel.y + 144, 14, {ControlKind::NextPage}, ">");
                if (controls.mayTakeBook)
                    DrawMenuButton(b, panel.x + 39, panel.y + 144, 98, {ControlKind::TakeBook},
                                   i18n::TrOr("lectern.take_book", "Take Book"));
            }
            void Press(ControlRef control, const WindowPress& press) const override {
                if (!press.left)
                    return;
                auto& screens = java::Of(press.live).javaScreens;
                const auto window = press.view.java.window;
                if (control.kind == ControlKind::PreviousPage)
                    screens.MenuButton(window, PreviousPagePacket, {});
                else if (control.kind == ControlKind::NextPage)
                    screens.MenuButton(window, NextPagePacket, {});
                else if (control.kind == ControlKind::TakeBook)
                    screens.MenuButton(window, TakeBookPacket, {});
            }
        };

        const ChoiceWindow grindstone{java::WindowKind::Grindstone}, loom{java::WindowKind::Loom},
            smithing{java::WindowKind::Smithing}, cartography{java::WindowKind::Cartography},
            stonecutter{java::WindowKind::Stonecutter};
        const LecternWindow lectern;
    }

    const InventoryWindow* WorkstationWindow(java::WindowKind kind) {
        switch (kind) {
        case java::WindowKind::Grindstone:
            return &grindstone;
        case java::WindowKind::Loom:
            return &loom;
        case java::WindowKind::Smithing:
            return &smithing;
        case java::WindowKind::Cartography:
            return &cartography;
        case java::WindowKind::Stonecutter:
            return &stonecutter;
        case java::WindowKind::Lectern:
            return &lectern;
        default:
            return nullptr;
        }
    }
}
