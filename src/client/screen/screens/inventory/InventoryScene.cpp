#include "client/screen/screens/inventory/RecipeBook.hpp"
#include "client/screen/screens/inventory/windows/WindowDrawing.hpp"
#include "client/systems/model/EffectData.hpp"
#include "util/Platform.hpp"

namespace perlin::ui {
    HudItem* ItemAt(InventoryView& view, SlotRef slot) {
        const auto pick = [&](auto& items) -> HudItem* {
            const auto index = static_cast<size_t>(slot.index);
            return index < items.size() ? &items[index] : nullptr;
        };
        switch (slot.part) {
        case SlotPart::Inventory:
            return pick(view.slots);
        case SlotPart::Armor:
            return pick(view.armor);
        case SlotPart::Offhand:
            return &view.offhand;
        case SlotPart::Crafting:
            return pick(view.craft);
        case SlotPart::Output:
            return &view.output;
        case SlotPart::Workbench:
            return pick(view.work);
        case SlotPart::Horse:
            return slot.index < inventory::kHorseEquipmentCount + view.horseChest ? pick(view.horseItems)
                                                                                  : nullptr;
        case SlotPart::Container:
            return pick(view.chestItems);
        }
        return nullptr;
    }

    const HudItem* ItemAt(const InventoryView& view, SlotRef slot) {
        return ItemAt(const_cast<InventoryView&>(view), slot);
    }

    std::vector<EffectRow> EffectRows(const std::vector<HudEffect>& effects) {
        std::vector<EffectRow> rows;
        for (const HudEffect& effect : effects) {
            EffectInfo info;
            if (GetEffectInfo(effect.id, info))
                rows.push_back({"mcres:effect_" + std::string(info.texture) + ".png", EffectLabel(effect),
                                EffectDuration(effect), effect.ambient});
            else
                rows.push_back({}); // an unknown effect leaves a gap
        }
        return rows;
    }

    InventoryPanel::InventoryPanel(const InventoryView& view, int guiW, int guiH) {
        const glm::ivec2 size = view.window->Size(view);
        w = size.x;
        h = size.y;
        x = (guiW - w) / 2 + (view.bookOpen ? kBookShift : 0);
        y = (guiH - h) / 2;
    }

    void BeginSlot(SceneBuilder& b, SceneTarget target, int x, int y) {
        kit::Begin(b, static_cast<float>(x), static_cast<float>(y), 18, 18, "slot", {}, "2").target = target;
    }

    void AddSlotItem(SceneBuilder& b, const HudItem& item, int countX, int countY) {
        if (item.Empty())
            return;
        SceneNode& node = kit::Item(b, 1, 1, 16, 16, item.Key(), "4");
        if (item.enchanted)
            node.glint = "1";
        if (item.count > 1)
            kit::Label(b, static_cast<float>(countX), static_cast<float>(countY), 19, "cnt",
                       kit::Plain(std::to_string(item.count)), "6");
    }

    void EndSlot(SceneBuilder& b) {
        kit::Box(b, 1, 1, 16, 16, "hl", {}, "5");
        b.End();
    }

    void AddEffectsPanel(SceneBuilder& b, const std::vector<EffectRow>& effects, int x, int y, int guiW) {
        const int space = guiW - x;
        if (effects.empty() || space < 32)
            return;
        const bool wide = space >= 120;
        const int count = static_cast<int>(effects.size());
        const int gap = count > 5 ? 132 / (count - 1) : 33;
        for (int i = 0; i < count; i++) {
            const EffectRow& effect = effects[static_cast<size_t>(i)];
            if (effect.texture.empty())
                continue;
            const int w = wide ? 120 : 32;
            kit::Begin(b, static_cast<float>(x), static_cast<float>(y + i * gap), static_cast<float>(w), 32,
                       "fx", {}, "2");
            SceneNode& back = kit::Image(b, 0, 0, static_cast<float>(w), 32,
                                         effect.ambient ? "mcres:ui_inv_effect_background_ambient.png"
                                                        : "mcres:ui_inv_effect_background.png",
                                         "1");
            back.nine = "4 4 4 4";
            kit::Image(b, 7, 7, 18, 18, effect.texture, "3");
            if (wide) {
                kit::Label(b, 28, 6, 0, "fxn", kit::Plain(effect.name), "4");
                kit::Label(b, 28, 16, 0, "fxd", kit::Plain(effect.time), "4");
            }
            b.End();
        }
    }

    SceneDoc WithInventoryClose(SceneDoc doc, int guiW) {
        if constexpr (platform::kMobile) {
            const InventoryCloseButton bounds(guiW);
            SceneBuilder b(doc.scene.nodes);
            auto& button =
                kit::Button(b, "inventory-close", bounds.x, bounds.y, bounds.size, kit::Plain("X"));
            button.h = bounds.size;
            button.z = "60";
        }
        return doc;
    }

    SceneDoc BuildInventoryScreen(const InventoryView& view, glm::vec2 pointer, int guiW, int guiH) {
        const InventoryWindow& window = *view.window;
        const InventoryPanel panel(view, guiW, guiH);
        const auto width = static_cast<float>(guiW), height = static_cast<float>(guiH);
        SceneDoc doc;
        doc.scene.theme = window.SceneTheme();
        auto& out = doc.scene.nodes;
        SceneBuilder b(out);
        kit::ContainerBackdrop(b, width, height);
        if (view.bookOpen)
            DrawRecipeBook(b, view, guiW, panel.y);
        AddEffectsPanel(b, view.effects, panel.x + kInvPanelW + 2, panel.y, guiW);

        std::vector<SceneNode> background;
        SceneBuilder backgroundBuilder(background);
        window.DrawBackground(backgroundBuilder, view);
        kit::Container(out, "panel", static_cast<float>(panel.x), static_cast<float>(panel.y),
                       static_cast<float>(panel.w), static_cast<float>(panel.h), "auto",
                       std::move(background));
        if (window.CraftingGrid() > 0)
            DrawRecipeBookButton(b, glm::ivec2(panel.x, panel.y) + window.BookButton());
        window.DrawContents(b, view, {panel.x, panel.y});

        std::vector<SceneNode> cursor, tooltip;
        SceneBuilder cursorBuilder(cursor), tooltipBuilder(tooltip);
        AddInventoryCursor(cursorBuilder, view.cursor, pointer);
        AddInventoryTooltip(tooltipBuilder, view, pointer, guiW, guiH);
        kit::TopLayer(out, width, height, "50", cursor, tooltip);
        return doc;
    }

    void AddInventoryCursor(SceneBuilder& b, const HudItem& stack, glm::vec2 pointer) {
        if (stack.Empty())
            return;
        kit::Begin(b, static_cast<float>(static_cast<int>(pointer.x) - 8),
                   static_cast<float>(static_cast<int>(pointer.y) - 8), 16, 16, {}, "cursor", "30");
        SceneNode& item = kit::Item(b, 0, 0, 16, 16, stack.Key());
        if (stack.enchanted)
            item.glint = "1";
        if (stack.count > 1)
            kit::Label(b, -3, 9, 19, "cnt", kit::Plain(std::to_string(stack.count)), "31");
        b.End();
    }

    void AddInventoryTooltip(SceneBuilder& b, const InventoryView& view, glm::vec2 pointer, int guiW,
                             int guiH) {
        if (!view.cursor.Empty())
            return;
        std::vector<TooltipLine> lines;
        const HudItem* item = nullptr;
        if (const auto* control = std::get_if<ControlRef>(&view.hovered.target)) {
            if (control->kind != ControlKind::Recipe)
                lines = view.window->Tooltip(*control, view);
            else if (static_cast<size_t>(control->index) < view.recipes.size())
                item = &view.recipes[static_cast<size_t>(control->index)].out;
        } else if (const auto slot = SlotOf(view.hovered.target)) {
            item = ItemAt(view, *slot);
        }
        if (item && !item->Empty())
            lines = BuildItemTooltip(*item, view.advancedTooltips, {}, view.javaTooltips);
        if (!lines.empty())
            AddTooltip(b, lines, static_cast<int>(pointer.x), static_cast<int>(pointer.y), guiW, guiH);
    }
}
