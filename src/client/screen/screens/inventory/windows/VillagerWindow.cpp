#include "client/screen/screens/inventory/windows/WindowDrawing.hpp"
#include "client/systems/multiplayer/java/GameSession.hpp"

#include "client/systems/multiplayer/GameSession.hpp"
#include "client/systems/multiplayer/HudItemConvert.hpp"

namespace perlin::ui {
    namespace {
        const session::JavaTradeView* CurrentTrade(const session::JavaScreenView& java) {
            if (java.tradeIndex < 0 || java.tradeIndex >= static_cast<int>(java.trades.size()))
                return nullptr;
            return &java.trades[static_cast<size_t>(java.tradeIndex)];
        }

        class VillagerWindow final : public InventoryWindow {
        public:
            glm::ivec2 SlotAt(SlotRef slot) const override {
                return {slot.index == 0 ? 35 : slot.index == 1 ? 61 : 119, 36};
            }
            void DrawBackground(SceneBuilder& b, const InventoryView&) const override {
                AddSprite(b, "ui_villager189.png", 0, 0, 176, 166, 0, 0);
            }
            void DrawContents(SceneBuilder& b, const InventoryView& view, glm::ivec2 panel) const override {
                DrawContainerSlots(b, view, panel, 3);
                DrawText(b, panel.x + 88 - static_cast<int>(view.title.size()) * 3, panel.y + 6, view.title);
                if (const auto* trade = CurrentTrade(view.java)) {
                    const auto offer = [&](const session::ItemStackInfo& info, int x, ControlKind kind) {
                        const HudItem item = perlin::ToHudItem(info);
                        if (item.Empty())
                            return;
                        kit::Begin(b, static_cast<float>(panel.x + x), static_cast<float>(panel.y + 17), 18,
                                   18, "slot", {}, "3")
                            .target = ControlRef{kind};
                        AddSlotItem(b, item, -1, 10);
                        b.End();
                    };
                    offer(trade->buy, 35, ControlKind::TradeBuy);
                    if (trade->hasSecond)
                        offer(trade->second, 61, ControlKind::TradeSecond);
                    offer(trade->sell, 119, ControlKind::TradeSell);
                    if (trade->disabled) {
                        kit::Begin(b, static_cast<float>(panel.x + 83), static_cast<float>(panel.y + 35), 28,
                                   21, {}, {}, "4")
                            .target = ControlRef{ControlKind::TradeLocked};
                        AddSprite(b, "ui_villager_x.png", 0, 0, 28, 21, 0, 0);
                        b.End();
                    }
                }
                if (view.java.tradeIndex > 0)
                    DrawPageArrow(b, panel.x + 17, panel.y + 17, {ControlKind::PreviousTrade}, false);
                if (view.java.tradeIndex < static_cast<int>(view.java.trades.size()) - 1)
                    DrawPageArrow(b, panel.x + 147, panel.y + 17, {ControlKind::NextTrade}, true);
                DrawInventoryLabel(b, panel);
                DrawPlayerSlots(b, view, panel);
            }

            std::vector<TooltipLine> Tooltip(ControlRef control, const InventoryView& view) const override {
                const auto* trade = CurrentTrade(view.java);
                if (!trade)
                    return {};
                const session::ItemStackInfo* offer = control.kind == ControlKind::TradeBuy ? &trade->buy
                                                      : control.kind == ControlKind::TradeSecond
                                                          ? &trade->second
                                                      : control.kind == ControlKind::TradeSell ? &trade->sell
                                                                                               : nullptr;
                if (!offer || offer->Empty())
                    return {};
                return BuildItemTooltip(perlin::ToHudItem(*offer), view.advancedTooltips, {}, true);
            }
            void Press(ControlRef control, const WindowPress& press) const override {
                if (!press.left)
                    return;
                if (control.kind == ControlKind::PreviousTrade)
                    java::Of(press.live).javaScreens.ChangeTrade(-1);
                else if (control.kind == ControlKind::NextTrade)
                    java::Of(press.live).javaScreens.ChangeTrade(1);
            }
        };

        const VillagerWindow villager;
    }

    const InventoryWindow& villagerWindow = villager;
}
