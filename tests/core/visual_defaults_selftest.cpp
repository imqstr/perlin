#include "client/systems/attachable/AnimationStyle.hpp"
#include "client/systems/config/AntiAliasing.hpp"
#include "client/systems/config/Options.hpp"

#include <gtest/gtest.h>

TEST(VisualDefaults, Defaults) {
    using namespace perlin;
    const Options defaults;
    EXPECT_TRUE(defaults.entityDamageTint) << "Entity hurt tint must remain enabled by default";
    EXPECT_FALSE(defaults.bedrockAnimations) << "Bedrock animations must be opt-in";
    EXPECT_EQ(defaults.lightingStyle, "java") << "Java lighting must be the default";
    EXPECT_EQ(defaults.antiAliasing, 0) << "Anti-aliasing must be off by default";
}

TEST(VisualDefaults, AnimationStyles) {
    using namespace perlin;
    for (bool bedrockAnimations : {false, true}) {
        const bool expected = !bedrockAnimations;
        for (int first : {0, 1, 2}) {
            for (int third : {0, 1, 2}) {
                anim::gFirstPersonStyle.store(first);
                anim::gThirdPersonStyle.store(third);
                EXPECT_EQ(anim::ClassicFirstPerson(bedrockAnimations), (first == 0 ? expected : first == 1))
                    << "Incorrect first-person animation style or plugin priority";
                EXPECT_EQ(anim::ClassicThirdPerson(bedrockAnimations), (third == 0 ? expected : third == 1))
                    << "Incorrect third-person animation style or plugin priority";
            }
        }
    }
}

TEST(VisualDefaults, AntialiasingMigration) {
    using namespace perlin;
    const Options defaults;
    anim::gFirstPersonStyle.store(0);
    anim::gThirdPersonStyle.store(0);
    EXPECT_EQ(antialiasing::FromStored(-1, false), 0) << "Missing AA setting should default to off";
    EXPECT_EQ(antialiasing::FromStored(-1, true), 4) << "Legacy RGSS migration changed";
    for (int level : antialiasing::kLevels) {
        EXPECT_EQ(antialiasing::FromStored(level, false), level) << "Explicit AA level lost";
        EXPECT_EQ(antialiasing::FromStored(level, true), level) << "Legacy RGSS overrode explicit AA";
        EXPECT_EQ(antialiasing::FromSlider(antialiasing::ToSlider(level)), level) << "AA slider mismatch";
    }
}
