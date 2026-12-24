#pragma once
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>

namespace perlin::items {
    // The look of a potion, in the order of the original.
    enum class PotionLook : uint8_t {
        Slowness = 0,
        Speed = 1,
        Strength = 4,
        Healing = 5,
        Harming = 6,
        Leaping = 7,
        Regeneration = 9,
        FireResistance = 11,
        WaterBreathing = 12,
        Invisibility = 13,
        NightVision = 15,
        Weakness = 17,
        Poison = 18,
        Decay = 19,
        TurtleMaster = 24,
        SlowFalling = 25,
        WindCharged = 26,
        Weaving = 27,
        Oozing = 28,
        Infested = 29,
        Plain = 31,
    };

    struct PotionKind {
        PotionLook look;
        std::string_view name;
    };

    // The kinds of potion, by the number that items and thrown bottles carry.
    inline constexpr PotionKind kPotionKinds[]{
        {PotionLook::Plain, "emptyPotion"},
        {PotionLook::Plain, "mundane"},
        {PotionLook::Plain, "mundane.extended"},
        {PotionLook::Plain, "thick"},
        {PotionLook::Plain, "awkward"},
        {PotionLook::NightVision, "nightVision"},
        {PotionLook::NightVision, "nightVision"},
        {PotionLook::Invisibility, "invisibility"},
        {PotionLook::Invisibility, "invisibility"},
        {PotionLook::Leaping, "jump"},
        {PotionLook::Leaping, "jump"},
        {PotionLook::Leaping, "jump"},
        {PotionLook::FireResistance, "fireResistance"},
        {PotionLook::FireResistance, "fireResistance"},
        {PotionLook::Speed, "moveSpeed"},
        {PotionLook::Speed, "moveSpeed"},
        {PotionLook::Speed, "moveSpeed"},
        {PotionLook::Slowness, "moveSlowdown"},
        {PotionLook::Slowness, "moveSlowdown"},
        {PotionLook::WaterBreathing, "waterBreathing"},
        {PotionLook::WaterBreathing, "waterBreathing"},
        {PotionLook::Healing, "heal"},
        {PotionLook::Healing, "heal"},
        {PotionLook::Harming, "harm"},
        {PotionLook::Harming, "harm"},
        {PotionLook::Poison, "poison"},
        {PotionLook::Poison, "poison"},
        {PotionLook::Poison, "poison"},
        {PotionLook::Regeneration, "regeneration"},
        {PotionLook::Regeneration, "regeneration"},
        {PotionLook::Regeneration, "regeneration"},
        {PotionLook::Strength, "damageBoost"},
        {PotionLook::Strength, "damageBoost"},
        {PotionLook::Strength, "damageBoost"},
        {PotionLook::Weakness, "weakness"},
        {PotionLook::Weakness, "weakness"},
        {PotionLook::Decay, "wither"},
        {PotionLook::TurtleMaster, "turtleMaster"},
        {PotionLook::TurtleMaster, "turtleMaster"},
        {PotionLook::TurtleMaster, "turtleMaster"},
        {PotionLook::SlowFalling, "slowFalling"},
        {PotionLook::SlowFalling, "slowFalling"},
        {PotionLook::Slowness, "moveSlowdown"},
        {PotionLook::WindCharged, "windCharged"},
        {PotionLook::Weaving, "weaving"},
        {PotionLook::Oozing, "oozing"},
        {PotionLook::Infested, "infested"},
    };

    constexpr PotionLook potionLook(int potion) {
        using enum PotionLook;
        // Java 1.8 keeps the effect in the low bits of a large damage value.
        constexpr PotionLook kJavaLooks[]{
            Plain,    Regeneration, Speed,    FireResistance, Poison,  Healing,        NightVision,  Plain,
            Weakness, Strength,     Slowness, Leaping,        Harming, WaterBreathing, Invisibility, Plain};
        if (potion >= 0x2000)
            return kJavaLooks[potion & 15];
        return potion >= 0 && potion < std::ssize(kPotionKinds) ? kPotionKinds[potion].look : Plain;
    }

    // An item that holds a potion: its list of pictures, its name and the frame of every look.
    struct PotionItem {
        std::string_view id, pictures, namePrefix, nameSuffix;
        int firstKind;
        std::array<uint8_t, 32> frames;
    };

    inline constexpr std::array<uint8_t, 32> kLingeringFrames{2, 1, 0,  0,  3,  4,  5,  6,  0,  7, 0,
                                                              8, 9, 10, 0,  11, 0,  12, 13, 14, 0, 0,
                                                              0, 0, 15, 16, 17, 18, 19, 20, 21, 0};
    inline constexpr PotionItem kPotionItems[]{
        {"potion", "potion_bottle_drinkable", "potion.", ".name", 0, {2,  1,  4,  3,  5,  6,  7,  8,
                                                                      9,  10, 11, 12, 13, 14, 15, 16,
                                                                      17, 18, 19, 20, 21, 22, 23, 24,
                                                                      25, 26, 27, 28, 29, 30, 31, 0}},
        {"splash_potion", "potion_bottle_splash", "potion.", ".splash.name", 0, {2,  1,  4,  3,  5,  6,  7,
                                                                                 8,  9,  10, 11, 12, 13, 14,
                                                                                 15, 16, 17, 18, 19, 20, 21,
                                                                                 22, 23, 0,  24, 25, 26, 27,
                                                                                 28, 29, 30, 0}},
        {"lingering_potion", "potion_bottle_lingering", "potion.", ".linger.name", 0, kLingeringFrames},
        {"arrow", "tipped_arrow", "tipped_arrow.effect.", "", 1, kLingeringFrames},
    };

    constexpr const PotionItem* potionItem(std::string_view id, int aux) {
        const auto* item = std::ranges::find(kPotionItems, id, &PotionItem::id);
        return item != std::end(kPotionItems) && aux >= item->firstKind ? item : nullptr;
    }

    constexpr int potionFrame(const PotionItem& item, int aux) {
        return item.frames[static_cast<size_t>(potionLook(aux - item.firstKind))];
    }

    inline std::optional<std::string> potionNameKey(std::string_view id, int aux) {
        const auto* item = potionItem(id, aux);
        const int kind = item ? aux - item->firstKind : -1;
        if (kind < 0 || kind >= std::ssize(kPotionKinds))
            return std::nullopt;
        return std::string(item->namePrefix).append(kPotionKinds[kind].name).append(item->nameSuffix);
    }
}
