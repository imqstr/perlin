#pragma once
#include <cstdint>
#include <optional>

namespace perlin::items {
    // The mining tools keep the numbers that block data uses.
    enum class ToolKind : uint8_t { None, Pickaxe, Axe, Shovel, Hoe, Shears, Sword, Spear, Mace, Trident };

    enum class Material : uint8_t {
        None,
        Wooden,
        Stone,
        Copper,
        Iron,
        Golden,
        Diamond,
        Netherite,
        Leather,
        Chainmail,
        Turtle
    };

    enum class ArmorSlot : int8_t { None = -1, Head, Chest, Legs, Feet };

    enum class UseKind : uint8_t {
        None,
        Eat,
        Drink,
        Bow,
        Crossbow,
        Trident,
        Spear,
        Shield,
        Spyglass,
        Brush,
        Horn
    };

    enum class Ammunition : uint8_t { None = 0, Arrow = 1, Firework = 2, ArrowOrFirework = 3 };

    enum class Rarity : uint8_t { Common, Uncommon, Rare, Epic };

    struct SpearTiming {
        int swingTicks;
        int raiseTicks;
        int dismountTicks;
        int knockbackTicks;
        int damageTicks;

        constexpr bool operator==(const SpearTiming&) const = default;
    };

    struct ItemDefinition {
        int maxDurability = 0;
        // Zero when Java and Bedrock agree.
        int javaMaxDurability = 0;
        int maxStack = 64;
        int useTicks = 0;
        int armorPoints = 0;
        ArmorSlot armorSlot = ArmorSlot::None;
        ToolKind tool = ToolKind::None;
        Material material = Material::None;
        UseKind useKind = UseKind::None;
        Ammunition shoots = Ammunition::None;
        Ammunition ammunition = Ammunition::None;
        Rarity rarity = Rarity::Common;
        // Held by its handle; empty when no server says so.
        std::optional<bool> handEquipped;
        bool alwaysEdible = false;
        bool glides = false;
        bool repeatsAirUse = false;
        bool allowedInOffhand = false;
        // Using it in the main hand does nothing, so the off hand may act instead.
        bool yieldsToOffhand = false;
        float useMovementModifier = 0.35f;
        const SpearTiming* spear = nullptr;
    };
}
