// Java creative inventory: twelve tabs filled from the client's own
// creative lists, with changes sent through java::Screens::ClickCreative.
#include "client/screen/screens/inventory/CreativeScreen.hpp"
#include "client/screen/screens/inventory/CreativeScroll.hpp"
#include "client/screen/screens/inventory/InventoryScreen.hpp"
#include "client/screen/screens/ScreenSupport.hpp"
#include "client/systems/multiplayer/HudItemConvert.hpp"
#include "client/systems/multiplayer/java/shared/CreativeClick.hpp"
#include "client/ui/GuiViewport.hpp"
#include "client/ui/Hud.hpp"
#include "client/ui/ItemTooltip.hpp"
#include "network/java/1.8.9/JavaCreative189.hpp"
#include "util/Strings.hpp"

#include <algorithm>
#include <vector>
#include <array>
#include <cctype>

namespace perlin::screen {
    namespace {
        namespace creativeMenu = java::creative;
        constexpr const char* kTitles[creativeMenu::kTabCount] = {
            "Building Blocks", "Decoration Blocks", "Redstone",   "Transportation",
            "Miscellaneous",   "Search Items",      "Foodstuffs", "Tools",
            "Combat",          "Brewing",           "Materials",  "Survival Inventory"};
        struct Target {
            creativeMenu::TargetKind kind = creativeMenu::Panel;
            int index = 0;
        };
        Target TargetFor(const std::string& id, int tab, const std::vector<int>& shown, int firstRow,
                         bool outside) {
            if (id.empty())
                return {outside ? creativeMenu::Outside : creativeMenu::Panel, 0};
            if (id == "del")
                return {creativeMenu::Destroy, 0};
            if (id == "off" && tab == creativeMenu::kInventoryTab)
                return {creativeMenu::PlayerSlot, creativeMenu::kOffhandSlot};
            const int n = id.size() > 1 ? std::atoi(id.c_str() + 1) : -1;
            if (id[0] == 'g' && tab != creativeMenu::kInventoryTab) {
                const int at = firstRow * creative_scroll::kColumns + n;
                if (at < 0 || at >= static_cast<int>(shown.size()))
                    return {}; // an empty tab slot
                return {creativeMenu::CatalogItem, shown[static_cast<size_t>(at)]};
            }
            if (id[0] == 's' && n >= 0 && n < creativeMenu::kMainSize + creativeMenu::kHotbarSize) {
                if (tab != creativeMenu::kInventoryTab)
                    return n < creativeMenu::kHotbarSize ? Target{creativeMenu::Hotbar, n} : Target{};
                return {creativeMenu::PlayerSlot,
                        n < creativeMenu::kHotbarSize ? creativeMenu::kFirstHotbarSlot + n : n};
            }
            if (id[0] == 'a' && n >= 0 && n < 4 && tab == creativeMenu::kInventoryTab)
                return {creativeMenu::PlayerSlot, creativeMenu::kFirstArmorSlot + n};
            return {};
        }
    }

    bool InventoryScreen::JavaCreativeKey(GameSession& live, const InputManager::Typed& t) {
        const auto is = [&](Action a) {
            const Binding& b = host.options.GetKey(a);
            if (t.mouse >= 0)
                return b.device == Binding::Device::Mouse && b.code == t.mouse;
            return !t.character && b.device == Binding::Device::Keyboard && t.key == b.code;
        };
        const bool hoverSlot = !hoverId.empty() && hoverId != "del" && hoverId[0] != 't' &&
                               hoverId != "scroll" && hoverId != "sbar";
        if (!hoverSlot)
            return false;
        const auto inv = live.GetInventory();
        const Target target = TargetFor(
            hoverId, javaTab, javaShown,
            creative_scroll::FirstRow(javaScroll, creative_scroll::RowCount(javaShown.size())), false);
        if (target.kind < creativeMenu::CatalogItem)
            return false;
        // GuiContainer.checkHotbarKeys: only with an empty cursor.
        for (int h = 0; h < creativeMenu::kHotbarSize; h++)
            if (is(static_cast<Action>(static_cast<int>(Action::Hotbar1) + h))) {
                if (inv.cursor.Empty())
                    live.javaScreens.ClickCreative(javaTab, target.kind, target.index, h, creativeMenu::Swap);
                return true;
            }
        if (javaTab == creativeMenu::kSearchTab)
            return false; // the search field takes every other key
        if (is(Action::Drop)) {
            live.javaScreens.ClickCreative(javaTab, target.kind, target.index, t.ctrl ? 1 : 0,
                                           creativeMenu::Drop);
            return true;
        }
        return false;
    }

    void InventoryScreen::UpdateJavaCreative(ui::Hud& hud, GameSession& live, int fbW, int fbH) {
        const auto now = Clock::now();
        if (javaOpenedFor != openedAt) {
            javaOpenedFor = openedAt;
            javaLoadedTab = -1;
            for (int tab = 0; tab < creativeMenu::kTabCount; ++tab)
                javaTabIcons[tab] = live.javaScreens.CreativeIcon(tab);

            javaSignature.clear();
            live.javaScreens.OpenCreative(); // initGui: onCraftGuiOpened on the player container
        }
        javaTab = std::clamp(javaTab, 0, creativeMenu::kTabCount - 1);
        if (javaLoadedTab != javaTab) {
            javaTabItems = live.javaScreens.CreativeItems(javaTab);
            javaLoadedTab = javaTab;
        }

        const auto& tabDef = java::creative189::kTabs[javaTab];
        javaShown.clear();
        const std::string needle = str::Lower(creative.search);
        for (size_t i = 0; i < javaTabItems.size(); ++i) {
            if (javaTab == creativeMenu::kSearchTab && !needle.empty()) {
                std::string text = str::Lower(javaTabItems[i].name);
                if (i < tabDef.count) {
                    const auto& entry = java::creative189::kEntries[tabDef.first + i];
                    text = str::Lower(entry.name);
                    if (entry.ench != 255)
                        text += "\n" + str::Lower(ui::JavaEnchantmentName(entry.ench, entry.level));
                }
                if (!text.contains(needle))
                    continue;
            }

            javaShown.push_back(static_cast<int>(i));
        }

        const int rows = creative_scroll::RowCount(javaShown.size());
        const bool scrollable =
            javaTab != creativeMenu::kInventoryTab && rows > creative_scroll::kVisibleRows;
        if (!scrollable)
            javaScroll = 0.0f;
        else
            javaScroll = creative_scroll::Wheel(javaScroll, host.inputManager.Scroll(), rows);
        int firstRow = creative_scroll::FirstRow(javaScroll, rows);

        ui::JavaCreativeView v;
        v.tab = javaTab;
        for (int t = 0; t < creativeMenu::kTabCount; ++t) {
            v.icons[static_cast<size_t>(t)] = ToHudItem(javaTabIcons[static_cast<size_t>(t)]);
            v.titles[static_cast<size_t>(t)] = kTitles[t];
        }
        for (int i = 0; i < creative_scroll::kVisibleCells; ++i) {
            const size_t at = static_cast<size_t>(firstRow * creative_scroll::kColumns + i);
            if (javaTab != creativeMenu::kInventoryTab && at < javaShown.size() &&
                static_cast<size_t>(javaShown[at]) < javaTabItems.size())
                v.grid[static_cast<size_t>(i)] = ToHudItem(javaTabItems[static_cast<size_t>(javaShown[at])]);
        }
        const auto inv = live.GetInventory();
        for (int i = 0; i < creativeMenu::kHotbarSize; i++)
            v.slots[static_cast<size_t>(i)] = ToHudItem(inv.hotbar[i]);
        for (int i = 0; i < creativeMenu::kMainSize; i++)
            v.slots[static_cast<size_t>(creativeMenu::kHotbarSize + i)] = ToHudItem(inv.main[i]);
        for (int i = 0; i < 4; i++)
            v.armor[static_cast<size_t>(i)] = ToHudItem(inv.armor[i]);
        v.hasOffhand =
            live.IsJava1122() || live.ServerProtocol() == static_cast<int>(java::Version::Release1201);
        if (v.hasOffhand)
            v.offhand = ToHudItem(inv.offhand);
        v.cursor = ToHudItem(inv.cursor);
        v.search = creative.search;
        v.effects = host.hudState.effects;
        v.advancedTooltips = host.advancedTooltips;

        const auto [scale, guiW, guiH] = ui::OverlayViewport(hud, fbW, fbH);
        const glm::vec2 pointer = screen::PointerOrPreview(host.input);
        const float gx = pointer.x / static_cast<float>(scale), gy = pointer.y / static_cast<float>(scale);
        if (hud.Overlay().HasOverlay()) {
            hud.Overlay().MouseMove(gx, gy);
            hud.UpdateOverlay(fbW, fbH, host.options.guiScale);
            hoverId = hud.Overlay().OverlayHover();
        }
        v.hovered = hoverId;
        v.mouseX = gx;
        v.mouseY = gy;
        const int px = (guiW - ui::kCreativeW) / 2, py = (guiH - ui::kCreativeH) / 2;
        const bool outside = gx < px || gy < py || gx >= px + ui::kCreativeW || gy >= py + ui::kCreativeH;

        const bool left = host.input.IsMouseDown(Mouse::Left), right = host.input.IsMouseDown(Mouse::Right);
        const bool middle = host.input.IsMouseDown(Mouse::Middle);
        const bool leftEdge = left && !leftDown, rightEdge = right && !rightDown,
                   middleEdge = middle && !middleDown;
        const bool shift = host.input.IsKeyDown(Key::Shift);
        const Target target = TargetFor(hoverId, javaTab, javaShown, firstRow, outside);
        bool refresh = false;
        if (leftEdge && hoverId.size() > 1 && hoverId[0] == 't' &&
            std::isdigit(static_cast<unsigned char>(hoverId[1]))) {
            // setCurrentCreativeTab (on release in the reference client; no packets).
            const int t = std::atoi(hoverId.c_str() + 1);
            if (t != javaTab) {
                javaTab = t;
                javaScroll = 0.0f;
                creative.search.clear();
            }
            refresh = true;
        } else if (leftEdge && scrollable && creative_scroll::HitTrack(gx, gy, px, py)) {
            javaScrollDrag = true;
        } else if (leftEdge || rightEdge || middleEdge) {
            const int button = leftEdge ? 0 : rightEdge ? 1 : 2;
            if (inv.cursor.Empty()) {
                // GuiContainer.mouseClicked without a held stack.
                if (button == 2)
                    live.javaScreens.ClickCreative(javaTab, target.kind, target.index, 2,
                                                   creativeMenu::Clone);
                else
                    live.javaScreens.ClickCreative(
                        javaTab, target.kind, target.index, button,
                        target.kind != creativeMenu::Outside && shift ? creativeMenu::QuickMove
                        : target.kind == creativeMenu::Outside        ? creativeMenu::Drop
                                                                      : creativeMenu::Pickup);
            } else {
                dragButton = button + 1;
                dragSlots.clear();
            }
            refresh = true;
        }
        // Drag splitting over hotbar (item tabs) or player slots (inventory tab).
        if (dragButton != 0) {
            const bool held = dragButton == 1 ? left : dragButton == 2 ? right : middle;
            if (held) {
                if (target.kind == creativeMenu::Hotbar || target.kind == creativeMenu::PlayerSlot) {
                    if (std::ranges::find(dragSlots, target.index) == dragSlots.end())
                        dragSlots.push_back(target.index);
                }
            } else {
                const int button = dragButton - 1;
                if (dragSlots.size() > 1)
                    live.javaScreens.DragCreative(javaTab, dragSlots, button == 1 ? 2 : button == 2 ? 3 : 1);
                else if (button == 2)
                    live.javaScreens.ClickCreative(javaTab, target.kind, target.index, 2,
                                                   creativeMenu::Clone);
                else
                    live.javaScreens.ClickCreative(javaTab, target.kind, target.index, button,
                                                   target.kind != creativeMenu::Outside && shift
                                                       ? creativeMenu::QuickMove
                                                       : creativeMenu::Pickup);
                dragButton = 0;
                dragSlots.clear();
                refresh = true;
            }
        }
        if (!left)
            javaScrollDrag = false;
        if (javaScrollDrag && scrollable)
            javaScroll = creative_scroll::Track(
                gy, static_cast<float>(py + creative_scroll::kTrackTop) + creative_scroll::kThumbCenter,
                creative_scroll::kTravel);
        leftDown = left;
        rightDown = right;
        middleDown = middle;
        (void)now;
        v.scroll = javaScroll;
        v.scrollable = scrollable;
        v.tab = javaTab;

        std::string signature = std::to_string(guiW) + "x" + std::to_string(guiH) + "|" + hoverId + "|" +
                                std::to_string(javaTab) + "|" +
                                std::to_string(static_cast<int>(javaScroll * 1000)) + "|" + creative.search;
        const auto sig = [&](const ui::HudItem& it) {
            signature += it.Key() + ":" + std::to_string(it.count) + ":" + std::to_string(it.aux) +
                         (it.enchanted ? "g;" : ";");
        };
        for (const auto& it : v.slots)
            sig(it);
        for (const auto& it : v.armor)
            sig(it);
        sig(v.offhand);
        sig(v.cursor);
        if (refresh)
            javaSignature.clear();
        if (javaLoadedTab != javaTab)
            return;
        if (signature != javaSignature || !hud.Overlay().HasOverlay()) {
            javaSignature = signature;
            std::string error;
            hud.Overlay().SetOverlay(ui::WithInventoryClose(ui::BuildJavaCreativeScreen(v, guiW, guiH), guiW),
                                     error);
            hud.Overlay().MouseMove(gx, gy);
        }
        hud.Overlay().MoveOverlayElement("cursor", static_cast<int>(gx) - 8, static_cast<int>(gy) - 8);
        {
            int tx, ty;
            ui::PlaceTooltip(static_cast<int>(gx), static_cast<int>(gy), guiW, guiH, tx, ty);
            hud.Overlay().MoveOverlayElement("tip", tx, ty);
        }
        hud.UpdateOverlay(fbW, fbH, host.options.guiScale);
    }
}
