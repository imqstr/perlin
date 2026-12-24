#pragma once
#include <compare>
#include <cstdint>
#include <string>
#include <variant>

namespace perlin::ui {
    enum class SlotPart : uint8_t {
        Inventory, // the hotbar, then the main rows
        Armor,
        Offhand,
        Crafting,
        Output,
        Workbench,
        Horse, // the equipment, then the chest
        Container
    };

    struct SlotRef {
        SlotPart part = SlotPart::Inventory;
        int index = 0;
        auto operator<=>(const SlotRef&) const = default;
    };

    enum class ControlKind : uint8_t {
        PlaceOne,
        CatalogItem,
        CreativeTab,
        DestroyItem,
        RecipeBook,
        PreviousRecipes,
        NextRecipes,
        Recipe,
        Enchantment,
        AnvilName,
        BeaconEffect,
        BeaconConfirm,
        BeaconCancel,
        PreviousTrade,
        NextTrade,
        TradeBuy,
        TradeSecond,
        TradeSell,
        TradeLocked,
        PreviousChoices,
        NextChoices,
        MenuChoice,
        PreviousPage,
        NextPage,
        TakeBook
    };

    struct ControlRef {
        ControlKind kind = ControlKind::PlaceOne;
        int index = 0;
        auto operator<=>(const ControlRef&) const = default;
    };

    using SceneTarget = std::variant<std::monostate, SlotRef, ControlRef>;

    // What the pointer is on: a control of a pack or a form by its id, or a typed target.
    struct SceneHit {
        std::string id;
        SceneTarget target;

        bool Empty() const {
            return id.empty() && std::holds_alternative<std::monostate>(target);
        }
        auto operator<=>(const SceneHit&) const = default;
    };
}
