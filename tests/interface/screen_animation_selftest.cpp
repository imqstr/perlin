#include "client/systems/hand/ScreenAnimation.hpp"
#include "client/systems/multiplayer/TitleTextState.hpp"
#include "client/systems/hud/EffectData.hpp"
#include <gtest/gtest.h>
#include <limits>
TEST(ScreenAnimation, TheSettingChoosesTheEdition) {
    EXPECT_FALSE(perlin::ui::FlatScreenAnimation(true, false));
    EXPECT_TRUE(perlin::ui::FlatScreenAnimation(true, true));
    EXPECT_TRUE(perlin::ui::FlatScreenAnimation(false, false))
        << "only Bedrock animates the icon of an effect";
}

TEST(ScreenAnimation, JavaTotemFollowsTheReference) {
    using namespace perlin::ui;
    // GameRenderer.renderItemActivationAnimation, evaluated outside of this program.
    struct Sample {
        float t, size, yaw, sway, aside;
    };
    constexpr Sample samples[] = {
        {0.0f, 50.0f, 0.0f, 6.0f, 0.0f},
        {0.1f, 186.61227f, 702.57737f, 4.18024f, 0.97577620f},
        {0.25f, 222.71332f, 888.23995f, -2.49688f, 0.31804808f},
        {0.5f, 224.99789f, 899.98916f, -3.92186f, 0.00981732f},
        {0.75f, 224.04040f, 895.06489f, 5.76102f, 0.20801172f},
        {0.95f, 144.74884f, 487.27975f, 1.50756f, 0.91040210f},
    };
    constexpr int width = 427, height = 241;
    const glm::vec2 drift(-0.5f, 1.0f);
    for (const Sample& s : samples) {
        SCOPED_TRACE(s.t);
        const glm::mat4 pose = JavaActivationPose(s.t, width, height, drift);
        EXPECT_NEAR(pose[3].x, 213.0f - 0.5f * 106.0f * s.aside, 0.02f) << "GUI sizes are halved as integers";
        EXPECT_NEAR(pose[3].y, 120.0f + 60.0f * s.aside, 0.02f);
        EXPECT_NEAR(glm::length(glm::vec3(pose[1])), s.size, 0.01f);
        const float yaw = glm::radians(s.yaw), sway = glm::radians(s.sway);
        // The upper edge of the item, whose height only the two small turns change.
        EXPECT_NEAR(pose[1].y, -s.size * std::cos(sway) * std::cos(sway), 0.02f);
        EXPECT_NEAR(pose[2].x, s.size * std::sin(yaw) * std::cos(sway), 0.2f);
    }
    EXPECT_NEAR(JavaActivationPose(0.5f, 320, 180, {})[3].x, 160.0f, 1e-4f);
    EXPECT_NEAR(glm::length(glm::vec3(JavaActivationPose(0.5f, 960, 540, {})[1])), 225.0f, 0.01f)
        << "the size is in GUI pixels";
}

TEST(ScreenAnimation, JavaTotemIsLitLikeAnItem) {
    using perlin::ui::JavaActivationLight;
    EXPECT_FLOAT_EQ(JavaActivationLight({0, 1, 0}), 0.4f);
    EXPECT_NEAR(JavaActivationLight({0, -1, 0}), 1.0f, 0.001f) << "GUI space counts downwards";
    // The recording of Java Edition shows the front at 0.455 +- 0.01 while the totem rests.
    const glm::mat4 pose = perlin::ui::JavaActivationPose(0.35f, 320, 180, {});
    EXPECT_NEAR(JavaActivationLight(glm::normalize(-glm::vec3(pose[2]))), 0.452f, 0.02f);
}

TEST(ScreenAnimation, BedrockIconMatchesTheRecording) {
    using namespace perlin::ui;
    // Fitted to single frames of a 1080 lines high recording: the vectors along the icon's right and up
    // edges and its centre, in pixels.
    struct Frame {
        float t;
        glm::vec2 right, up, centre;
    };
    constexpr float width = 1080, height = 1080;
    constexpr Frame frames[] = {
        {0.3815f, {-447.3f, -35.6f}, {47.2f, -342.2f}, {551.9f, 491.7f}},
        {0.3976f, {-447.5f, -35.9f}, {47.2f, -342.1f}, {552.0f, 491.7f}},
        {0.7202f, {-446.6f, 32.2f}, {-43.1f, -342.5f}, {529.3f, 491.7f}},
        {0.8169f, {-387.3f, 33.3f}, {-57.9f, -333.0f}, {525.6f, 494.0f}},
        {0.9621f, {173.7f, 0.8f}, {0.6f, -155.8f}, {540.1f, 538.4f}},
    };
    for (const Frame& f : frames) {
        SCOPED_TRACE(f.t);
        const auto c = BedrockActivation(f.t - 0.05f, width, height).corners;
        const glm::vec2 centre = (c[0] + c[1] + c[2] + c[3]) * 0.25f;
        EXPECT_LT(glm::distance(c[1] - c[0], f.right), 4.0f);
        EXPECT_LT(glm::distance(c[0] - c[3], f.up), 4.0f);
        EXPECT_LT(glm::distance(centre, f.centre), 1.5f);
    }
}

TEST(ScreenAnimation, BedrockIconStartsLargeAndEnds) {
    using perlin::ui::BedrockActivation;
    const auto tall = [](float t, float height) {
        const auto c = BedrockActivation(t, 1920, height).corners;
        return glm::distance(c[0], c[3]);
    };
    EXPECT_GT(tall(0.0f, 1080), 0.45f * tall(0.45f, 1080)) << "there is no slow start from nothing";
    EXPECT_NEAR(tall(0.45f, 2160), 2.0f * tall(0.45f, 1080), 0.1f);
    EXPECT_NEAR(BedrockActivation(0.45f, 1920, 1080).light, 0.825f, 0.04f);
    EXPECT_EQ(BedrockActivation(0.95f, 1920, 1080).light, 0.0f);
    EXPECT_EQ(BedrockActivation(-0.01f, 1920, 1080).light, 0.0f);
    EXPECT_EQ(BedrockActivation(std::numeric_limits<float>::quiet_NaN(), 1920, 1080).light, 0.0f);
}

TEST(ScreenAnimation, RepeatedActionBarTextRestarts) {
    using namespace perlin::ui;
    perlin::TitleTextState text;
    auto now = perlin::TitleTextState::Clock::now();
    text.SetAction("3", now);
    auto serial = text.actionSerial;
    text.SetAction("3", now + std::chrono::seconds(1));
    EXPECT_EQ(text.actionSerial, serial + 1);
    EXPECT_EQ(text.ActionRemaining(now + std::chrono::seconds(1)), 60);
}

TEST(ScreenAnimation, EffectIcons) {
    using namespace perlin::ui;
    EffectInfo hero;
    EXPECT_TRUE(GetEffectInfo(29, hero));
    EXPECT_EQ(std::string(hero.texture), "hero_of_the_village");
}
