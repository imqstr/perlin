#include "client/systems/player/InteractionRules.hpp"

#include <gtest/gtest.h>
#include <string>
#include <string_view>
#include <vector>

TEST(InteractionRules, ListsBlocksWithAndWithoutNamespace) {
    using perlin::interaction::ListsDestroyableBlock;
    const std::vector<std::string> entries{"minecraft:stone", "dirt", "custom:glass"};
    for (std::string_view block : {"stone", "minecraft:stone", "dirt", "minecraft:dirt", "custom:glass"}) {
        ASSERT_TRUE(ListsDestroyableBlock(entries, block)) << "Missing CanDestroy match for " << block;
    }

    for (std::string_view block :
         {"glass", "minecraft:glass", "custom:stone", "Stone", "minecraft:minecraft:stone", ""}) {
        ASSERT_FALSE(ListsDestroyableBlock(entries, block)) << "Unexpected CanDestroy match for " << block;
    }

    EXPECT_FALSE(ListsDestroyableBlock({}, "stone")) << "An empty CanDestroy list matched a block";
}

TEST(InteractionRules, ThrowablesRepeatInTheAir) {
    using perlin::interaction::RepeatsAirUse;
    static_assert(RepeatsAirUse("minecraft:ender_pearl"));
    static_assert(RepeatsAirUse("minecraft:wind_charge"));
    for (const auto name : {"minecraft:snowball", "minecraft:egg", "minecraft:blue_egg",
                            "minecraft:brown_egg", "minecraft:ender_eye", "minecraft:experience_bottle",
                            "minecraft:splash_potion", "minecraft:lingering_potion", "minecraft:trident"}) {
        ASSERT_TRUE(RepeatsAirUse(name)) << "Missing repeated air use for " << name;
    }
    static_assert(!RepeatsAirUse("minecraft:crossbow"));
    static_assert(!RepeatsAirUse("custom:wind_charge"));
    static_assert(!RepeatsAirUse(""));
    using perlin::interaction::ThrowSwingsArm;
    static_assert(ThrowSwingsArm("minecraft:ender_pearl"));
    static_assert(ThrowSwingsArm("minecraft:fishing_rod"));
    static_assert(!ThrowSwingsArm("minecraft:trident"));
    static_assert(!ThrowSwingsArm("minecraft:bow"));
}

TEST(InteractionRules, EntitiesTakeUse) {
    using perlin::interaction::RepeatsAirUse;

    struct EntityCase {
        std::string_view type;
        bool interactable;
        bool takesUse;
        bool takesFoodUse;
    };
    constexpr EntityCase cases[] = {
        {"minecraft:cushion", true, true, true},
        {"custom:oak_boat", true, true, true},
        {"custom:chest_raft", true, true, true},
        {"minecraft:chest_boat", true, true, true},
        {"minecraft:minecart", true, true, true},
        {"minecraft:chest_minecart", true, true, true},
        {"minecraft:hopper_minecart", true, true, true},
        {"minecraft:tnt_minecart", true, false, true},
        {"custom:minecart", true, false, false},
        {"minecraft:villager", true, true, true},
        {"minecraft:horse", true, true, true},
        {"minecraft:cow", true, false, true},
        {"minecraft:arrow", false, false, true},
        {"minecraft:player", false, false, true},
        {"", false, false, false},
    };

    // Food use is queried separately from whether the entity can be targeted.
    for (const auto& test : cases) {
        EXPECT_EQ(perlin::frame::IsInteractable(test.type), test.interactable) << test.type;
        EXPECT_EQ(perlin::frame::InteractionTakesUse(test.type, false), test.takesUse) << test.type;
        EXPECT_EQ(perlin::frame::InteractionTakesUse(test.type, true), test.takesFoodUse) << test.type;
    }
}
