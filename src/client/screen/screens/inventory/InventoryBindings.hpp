#pragma once
#include "client/systems/model/HudState.hpp"
#include "client/systems/text/ChatFormat.hpp"

#include <optional>
#include <string>
#include <string_view>

namespace perlin::ui {
    enum class InventoryLayout { Survival, RecipeBook, Creative };

    // The common slot panel gates both its border and its tooltip on this
    // global, including for empty slots. Perlin has no pinned bundle popup.
    constexpr bool ShowSlotHover(std::string_view name) {
        return name == "#show_persistent_bundle_hover_text";
    }

    constexpr std::optional<bool> InventoryLayoutFlag(std::string_view name, InventoryLayout layout) {
        if (name == "#is_survival_layout")
            return layout == InventoryLayout::Survival;
        if (name == "#is_recipe_book_layout")
            return layout == InventoryLayout::RecipeBook;
        if (name == "#is_creative_layout")
            return layout == InventoryLayout::Creative;
        return std::nullopt;
    }

    inline std::string InventoryHoverText(const HudItem& item, std::string_view defaultName) {
        if (item.Empty())
            return {};
        std::string text(item.customName.empty() ? defaultName : std::string_view(item.customName));
        for (const auto& line : item.lore) {
            text += "\n§5§o";
            text += FormatLoreLine(line);
        }
        return text;
    }

    inline void AppendInventoryTextSignature(std::string& signature, const HudItem& item) {
        const auto append = [&](const std::string& value) {
            signature += std::to_string(value.size());
            signature += ':';
            signature += value;
        };
        append(item.customName);
        signature += std::to_string(item.lore.size());
        signature += ':';
        for (const auto& line : item.lore)
            append(line);
    }
}
