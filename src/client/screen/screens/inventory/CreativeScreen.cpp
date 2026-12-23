#include "client/screen/screens/inventory/CreativeScreen.hpp"
#include "util/Resources.hpp"

#include "client/ui/ItemTooltip.hpp"
#include "client/systems/text/FormatCodes.hpp"
#include "client/ui/SceneKit.hpp"
#include "client/ui/TextEdit.hpp"
#include "client/ui/UiSprite.hpp"

#include <algorithm>
#include <cstdlib>

namespace perlin::ui {
    namespace scroll = screen::creative_scroll;
    void CreativeTabPos(int tab, int& x, int& y, bool& top) {
        top = tab != kCreativeSurvivalTab;
        const int col = tab == kCreativeSearchTab || tab == kCreativeSurvivalTab ? 6 : tab;
        x = 27 * col;
        if (col == 6)
            x = kCreativeW - 27 + 1;
        y = top ? -28 : kCreativeH - 4;
    }

    void CreativeCommon::ReadPlayer(const InventoryView& inventory) {
        slots = inventory.slots;
        armor = inventory.armor;
        offhand = inventory.offhand;
        cursor = inventory.cursor;
        effects = inventory.effects;
        dialFrames = inventory.dialFrames;
        advancedTooltips = inventory.advancedTooltips;
    }

    namespace {
        constexpr int noIcon = -1;

        void Cell(SceneBuilder& b, SceneTarget target, glm::ivec2 at, const HudItem& item,
                  int iconIndex = noIcon, creative::CellKind kind = creative::CellKind::Item) {
            BeginSlot(b, target, at.x, at.y);
            if (kind == creative::CellKind::ExpandedGroup)
                kit::Box(b, 1, 1, 16, 16, "ghdr", {}, "3");
            else if (kind == creative::CellKind::GroupItem)
                kit::Box(b, 1, 1, 16, 16, "gbg", {}, "3");
            if (item.Empty() && iconIndex != noIcon)
                AddSprite(b, "ui_slot_icons.png", iconIndex * 16, 0, 16, 16, 1, 1);
            AddSlotItem(b, item, -1, 10);
            if (kind == creative::CellKind::CollapsedGroup || kind == creative::CellKind::ExpandedGroup)
                kit::Image(b, 10, 10, 7, 7,
                           kind == creative::CellKind::CollapsedGroup
                               ? "textures/ui/recipe_book_expand_icon"
                               : "textures/ui/recipe_book_collapse_icon",
                           "6");
            EndSlot(b);
        }

        void ArmorCells(SceneBuilder& b, const CreativeCommon& view, glm::ivec2 panel) {
            for (int i = 0; i < 4; i++)
                Cell(b, SlotRef{SlotPart::Armor, i},
                     panel + glm::ivec2(i < 2 ? 53 : 107, i % 2 == 0 ? 5 : 32),
                     view.armor[static_cast<size_t>(i)], i);
        }
        void OffhandCell(SceneBuilder& b, const CreativeCommon& view, glm::ivec2 panel) {
            constexpr int shieldIcon = 4;
            Cell(b, SlotRef{SlotPart::Offhand}, panel + glm::ivec2(34, 19), view.offhand, shieldIcon);
        }
        void MainCells(SceneBuilder& b, const CreativeCommon& view, glm::ivec2 panel) {
            for (int i = inventory::kHotbarCount; i < inventory::kInventoryCount; i++)
                Cell(b, SlotRef{SlotPart::Inventory, i}, panel + glm::ivec2(8 + i % 9 * 18, 35 + i / 9 * 18),
                     view.slots[static_cast<size_t>(i)]);
        }
        void HotbarCells(SceneBuilder& b, const CreativeCommon& view, glm::ivec2 panel) {
            for (int i = 0; i < inventory::kHotbarCount; i++)
                Cell(b, SlotRef{SlotPart::Inventory, i}, panel + glm::ivec2(8 + i * 18, 111),
                     view.slots[static_cast<size_t>(i)]);
        }
        void DestroyCell(SceneBuilder& b, glm::ivec2 panel) {
            Cell(b, ControlRef{ControlKind::DestroyItem}, panel + glm::ivec2(172, 111), {});
        }
        void GridCell(SceneBuilder& b, const CreativeCommon& view, glm::ivec2 panel, int i,
                      creative::CellKind kind = creative::CellKind::Item) {
            Cell(b, ControlRef{ControlKind::CatalogItem, i},
                 panel + glm::ivec2(8 + i % scroll::kColumns * 18, 17 + i / scroll::kColumns * 18),
                 view.grid[static_cast<size_t>(i)], noIcon, kind);
        }

        const HudItem* HoveredItem(const CreativeCommon& view) {
            if (const auto* control = std::get_if<ControlRef>(&view.hovered.target))
                return control->kind == ControlKind::CatalogItem
                           ? &view.grid[static_cast<size_t>(control->index)]
                           : nullptr;
            const auto slot = SlotOf(view.hovered.target);
            if (!slot)
                return nullptr;
            if (slot->part == SlotPart::Inventory)
                return &view.slots[static_cast<size_t>(slot->index)];
            if (slot->part == SlotPart::Armor)
                return &view.armor[static_cast<size_t>(slot->index)];
            return slot->part == SlotPart::Offhand ? &view.offhand : nullptr;
        }

        void AddScrollbar(SceneBuilder& scrollbar, int px, int py, float position, bool enabled) {
            const int thumb =
                scroll::kTrackTop + static_cast<int>(scroll::kTravel * std::clamp(position, 0.0f, 1.0f));
            kit::Begin(scrollbar, static_cast<float>(px + (scroll::kTrackLeft + 1)),
                       static_cast<float>(py + thumb), 12, scroll::kThumbHeight, {}, "scroll", "3");
            AddSprite(scrollbar, "ui_creative_misc.png", enabled ? 0 : 12, 0, 12, scroll::kThumbHeight, 0, 0);
            scrollbar.End();
            kit::Box(scrollbar, static_cast<float>(px + scroll::kTrackLeft),
                     static_cast<float>(py + scroll::kTrackTop), 14, scroll::kTrackHeight, {}, "sbar");
        }

        void AssembleCreativeScreen(SceneDoc& doc, int guiW, int guiH, int px, int py) {
            doc.scene.theme = Theme::Creative;
            auto& lists = doc.scene.lists;
            auto& out = doc.scene.nodes;
            SceneBuilder backdrop(out);
            kit::ContainerBackdrop(backdrop, static_cast<float>(guiW), static_cast<float>(guiH));
            kit::Container(out, "panel", static_cast<float>(px), static_cast<float>(py), kCreativeW,
                           kCreativeH, "2", std::move(lists["chrome"]));
            kit::Append(out, lists["tabs"]);
            kit::Append(out, lists["effects"]);
            kit::Append(out, lists["search"]);
            kit::Append(out, lists["scrollbar"]);
            kit::Append(out, lists["slots"]);
            kit::TopLayer(out, static_cast<float>(guiW), static_cast<float>(guiH), "50", lists["cursor"],
                          lists["tooltip"]);
            lists.clear();
        }

        const char* ChromeFor(int tab) {
            if (tab == kCreativeSurvivalTab)
                return "ui_creative_survival.png";
            if (tab == kCreativeSearchTab)
                return "ui_creative_search.png";
            return "ui_creative_items.png";
        }
    }

    SceneDoc BuildCreativeScreen(const CreativeView& v, glm::vec2 pointer, int guiW, int guiH) {
        const int px = (guiW - kCreativeW) / 2, py = (guiH - kCreativeH) / 2;
        const glm::ivec2 panel(px, py);
        const bool survival = v.tab == kCreativeSurvivalTab;
        SceneDoc doc;
        SceneBuilder tabs(doc.scene.lists["tabs"]);
        for (int t = 0; t < kCreativeTabs; t++) {
            if (!v.tabPresent[static_cast<size_t>(t)])
                continue;
            int x, y;
            bool top;
            CreativeTabPos(t, x, y, top);
            const bool selected = t == v.tab;
            const int row = (top ? 0 : 2) + (selected ? 1 : 0);
            const int col = t == kCreativeSearchTab || t == kCreativeSurvivalTab ? 6 : t;
            kit::Begin(tabs, static_cast<float>(px + x), static_cast<float>(py + y), 26, 32,
                       selected ? "tab on" : "tab off", {}, selected ? "3" : "1")
                .target = ControlRef{ControlKind::CreativeTab, t};
            AddSprite(tabs, "ui_creative_tabs.png", col * 26, row * 32, 26, 32, 0, 0);
            tabs.End();
            const int iy = py + y + (top ? 9 : 7);
            // Category controls use fixed composite UI textures. A packet's
            // group icon belongs to its collapsible grid header, not this tab.
            const char* texture = t < 4                     ? creative::kTabTextures[static_cast<size_t>(t)]
                                  : t == kCreativeSearchTab ? "textures/ui/magnifyingGlass"
                                                            : "textures/ui/inventory_icon";
            const bool inventory = t == kCreativeSurvivalTab;
            const bool searchTab = t == kCreativeSearchTab;
            const float iconW = inventory ? 19.0f : searchTab ? 16.0f : 17.0f;
            const float iconH = inventory ? 13.0f : searchTab ? 16.0f : 17.0f;
            SceneNode& node =
                kit::Image(tabs, static_cast<float>(px + x + (inventory ? 4 : 5)),
                           static_cast<float>(iy + (inventory ? 2 : 0)), iconW, iconH, texture, "4");
            node.cls = "ticon";
        }

        SceneBuilder slots(doc.scene.lists["slots"]);
        SceneBuilder search(doc.scene.lists["search"]);
        SceneBuilder scrollbar(doc.scene.lists["scrollbar"]);
        kit::Label(slots, static_cast<float>(px + 8), static_cast<float>(py + 6), 0, "label",
                   survival ? std::vector<SceneRun>()
                            : kit::Formatted(v.tabTitles[static_cast<size_t>(v.tab)]),
                   "3");
        if (survival) {
            ArmorCells(slots, v, panel);
            OffhandCell(slots, v, panel);
            MainCells(slots, v, panel);
            DestroyCell(slots, panel);
        } else {
            for (int i = 0; i < scroll::kVisibleCells; i++)
                GridCell(slots, v, panel, i, v.gridKinds[static_cast<size_t>(i)]);
            AddScrollbar(scrollbar, px, py, v.scroll, v.scrollable);
            if (v.tab == kCreativeSearchTab)
                kit::Label(search, static_cast<float>(px + 84), static_cast<float>(py + 6), 0, "search",
                           TextFieldRuns(v.search, true), "3");
        }
        HotbarCells(slots, v, panel);

        SceneBuilder cursor(doc.scene.lists["cursor"]);
        AddInventoryCursor(cursor, v.cursor, pointer);

        SceneBuilder tooltip(doc.scene.lists["tooltip"]);
        if (v.cursor.Empty()) {
            const auto* control = std::get_if<ControlRef>(&v.hovered.target);
            const HudItem* item = HoveredItem(v);
            std::string name;
            if (control && control->kind == ControlKind::CatalogItem) {
                const auto cell = static_cast<size_t>(control->index);
                name = v.gridNames[cell];
                if (v.gridKinds[cell] == creative::CellKind::CollapsedGroup ||
                    v.gridKinds[cell] == creative::CellKind::ExpandedGroup)
                    item = nullptr;
            } else if (control && control->kind == ControlKind::CreativeTab) {
                name = v.tabTitles[static_cast<size_t>(control->index)];
            }
            std::vector<TooltipLine> lines;
            if (item && !item->Empty())
                lines = BuildItemTooltip(*item, v.advancedTooltips, name);
            else if (!name.empty())
                lines.push_back({name, 0xFFFFFF, false});
            AddTooltip(tooltip, lines, static_cast<int>(pointer.x), static_cast<int>(pointer.y), guiW, guiH);
        }

        SceneBuilder chrome(doc.scene.lists["chrome"]);
        AddSprite(chrome, ChromeFor(v.tab), 0, 0, kCreativeW, kCreativeH, 0, 0);
        SceneBuilder effects(doc.scene.lists["effects"]);
        AddEffectsPanel(effects, v.effects, px + kCreativeW + 2, py, guiW);

        AssembleCreativeScreen(doc, guiW, guiH, px, py);
        return doc;
    }

    void JavaCreativeTabPos(int tab, int& x, int& y, bool& top) {
        top = tab < 6;
        const int col = tab % 6;
        x = col == 5 ? kCreativeW - 27 + 1 : 27 * col;
        y = top ? -28 : kCreativeH - 4;
    }

    SceneDoc BuildJavaCreativeScreen(const JavaCreativeView& v, glm::vec2 pointer, int guiW, int guiH) {
        const int px = (guiW - kCreativeW) / 2, py = (guiH - kCreativeH) / 2;
        const glm::ivec2 panel(px, py);
        const bool survival = v.tab == 11, search = v.tab == 5;
        SceneDoc doc;
        SceneBuilder tabs(doc.scene.lists["tabs"]);
        for (int t = 0; t < 12; t++) {
            int x, y;
            bool top;
            JavaCreativeTabPos(t, x, y, top);
            const bool selected = t == v.tab;
            const int row = (top ? 0 : 2) + (selected ? 1 : 0);
            const int col = t % 6 == 5 ? 6 : t % 6;
            kit::Begin(tabs, static_cast<float>(px + x), static_cast<float>(py + y), 26, 32,
                       selected ? "tab on" : "tab off", {}, selected ? "3" : "1")
                .target = ControlRef{ControlKind::CreativeTab, t};
            AddSprite(tabs, "ui_creative_tabs.png", col * 26, row * 32, 26, 32, 0, 0);
            if (!v.icons[static_cast<size_t>(t)].Empty())
                kit::Item(tabs, 5, top ? 9 : 7, 16, 16, v.icons[static_cast<size_t>(t)].Key(), "4");
            tabs.End();
        }
        SceneBuilder slots(doc.scene.lists["slots"]);
        SceneBuilder scrollbar(doc.scene.lists["scrollbar"]);
        SceneBuilder searchList(doc.scene.lists["search"]);
        if (!survival)
            kit::Label(slots, static_cast<float>(px + 8), static_cast<float>(py + 6), 0, "label",
                       kit::Formatted(v.titles[static_cast<size_t>(v.tab)]), "3");
        if (survival) {
            ArmorCells(slots, v, panel);
            MainCells(slots, v, panel);
            if (v.hasOffhand)
                OffhandCell(slots, v, panel);
            DestroyCell(slots, panel);
        } else {
            for (int i = 0; i < scroll::kVisibleCells; i++)
                GridCell(slots, v, panel, i);
            AddScrollbar(scrollbar, px, py, v.scroll, v.scrollable);
            if (search)
                kit::Label(searchList, static_cast<float>(px + 84), static_cast<float>(py + 6), 0, "search",
                           TextFieldRuns(v.search, true), "3");
        }
        HotbarCells(slots, v, panel);

        SceneBuilder cursor(doc.scene.lists["cursor"]);
        AddInventoryCursor(cursor, v.cursor, pointer);
        SceneBuilder tooltip(doc.scene.lists["tooltip"]);
        if (v.cursor.Empty()) {
            const auto* control = std::get_if<ControlRef>(&v.hovered.target);
            std::vector<TooltipLine> lines;
            if (const HudItem* item = HoveredItem(v); item && !item->Empty())
                lines = BuildItemTooltip(*item, v.advancedTooltips, {}, true);
            else if (control && control->kind == ControlKind::CreativeTab)
                lines.push_back({v.titles[static_cast<size_t>(control->index)], 0xFFFFFF, false});
            AddTooltip(tooltip, lines, static_cast<int>(pointer.x), static_cast<int>(pointer.y), guiW, guiH);
        }
        SceneBuilder chrome(doc.scene.lists["chrome"]);
        AddSprite(chrome,
                  survival ? "ui_creative_survival.png"
                  : search ? "ui_creative_search.png"
                           : "ui_creative_items.png",
                  0, 0, kCreativeW, kCreativeH, 0, 0);
        SceneBuilder effects(doc.scene.lists["effects"]);
        AddEffectsPanel(effects, v.effects, px + kCreativeW + 2, py, guiW);
        AssembleCreativeScreen(doc, guiW, guiH, px, py);
        return doc;
    }
}
