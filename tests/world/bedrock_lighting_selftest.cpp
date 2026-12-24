#include "client/systems/gfx/BedrockLighting.hpp"

#include <gtest/gtest.h>
#include <array>
#include <cmath>

namespace {
    using Lightmap = std::array<uint8_t, perlin::kLightmapBytes>;

    std::array<uint8_t, 4> Texel(const Lightmap& map, int sky, int block) {
        const auto i = (sky * perlin::kLightmapSize + block) * 4;
        return {map[i], map[i + 1], map[i + 2], map[i + 3]};
    }

    Lightmap Build(const perlin::BedrockLightingInputs& inputs) {
        Lightmap map;
        perlin::BuildBedrockLightmap(perlin::ResolveBedrockLightmap(inputs), map.data());
        return map;
    }
}

TEST(BedrockLighting, SkyWrapsAround) {
    const auto sky = perlin::SampleBedrockSky(6000);
    EXPECT_EQ(sky.angle, 0.0f) << "noon has no horizon glow";
    EXPECT_EQ(sky.horizon.a, 0.0f);
    EXPECT_EQ(perlin::SampleBedrockSky(-6000).angle, perlin::SampleBedrockSky(18000).angle)
        << "negative world times wrap to the same sky";
}

TEST(BedrockLighting, NoonNightAndLightning) {
    perlin::BedrockLightingInputs inputs;
    inputs.brightness = 0.0f;
    const auto noon = Build(inputs);
    EXPECT_EQ(Texel(noon, 0, 0), (std::array<uint8_t, 4>{14, 14, 14, 255}))
        << "the raster pipeline applies both ambient passes";
    EXPECT_EQ(Texel(noon, 15, 0), (std::array<uint8_t, 4>{250, 250, 250, 255}))
        << "daylight composes to the native byte range";
    EXPECT_EQ(Texel(noon, 0, 8), (std::array<uint8_t, 4>{98, 79, 54, 255}))
        << "block light composes independent red, green and blue curves";

    inputs.worldTicks = 18000.0;
    const auto night = Build(inputs);
    EXPECT_EQ(Texel(night, 15, 0), (std::array<uint8_t, 4>{42, 42, 71, 255}))
        << "midnight uses the native sky floor and blue tint";
    EXPECT_EQ(Texel(night, 0, 8), Texel(noon, 0, 8)) << "the time of day does not change block-only light";
    inputs.lightningFlash = true;
    const auto flash = Build(inputs);
    EXPECT_EQ(Texel(flash, 15, 0)[2], Texel(noon, 15, 0)[2])
        << "the lightning sky branch uses unscaled sky light";
    EXPECT_GT(Texel(flash, 15, 0)[0], Texel(night, 15, 0)[0]);
}

TEST(BedrockLighting, RainAndTwilight) {
    perlin::BedrockLightingInputs inputs;
    inputs.brightness = 0.0f;
    const auto noon = Build(inputs);

    inputs = {};
    inputs.brightness = 0.0f;
    inputs.rain = 1.0f;
    const auto rain = Build(inputs);
    EXPECT_LT(Texel(rain, 15, 0)[0], Texel(noon, 15, 0)[0]) << "rain attenuates daylight";
    inputs.worldTicks = 12500.0;
    inputs.rain = 0.0f;
    const auto twilight = Texel(Build(inputs), 15, 0);
    EXPECT_GT(twilight[0], twilight[1]) << "the horizon contributes warm color";
}

TEST(BedrockLighting, NetherAndEnd) {
    perlin::BedrockLightingInputs inputs;
    inputs.brightness = 0.0f;
    inputs.dimension = perlin::Dimension::Nether;
    const auto nether = Build(inputs);
    EXPECT_EQ(Texel(nether, 0, 0), (std::array<uint8_t, 4>{61, 76, 68, 255}))
        << "the Nether uses its own ambient color";
    EXPECT_EQ(Texel(nether, 15, 8), Texel(nether, 0, 8)) << "the Nether ignores sky levels";

    inputs.dimension = perlin::Dimension::End;
    const auto end = Build(inputs);
    inputs.worldTicks = 18000.0;
    inputs.rain = inputs.thunder = 1.0f;
    EXPECT_EQ(Build(inputs), end) << "the End uses a fixed celestial angle without weather";
}

TEST(BedrockLighting, NightVisionAndBrightness) {
    perlin::BedrockLightingInputs inputs;
    inputs.brightness = 0.0f;
    const auto noon = Build(inputs);

    inputs = {};
    inputs.brightness = 0.0f;
    inputs.nightVision = 1.0f;
    const auto vision = Texel(Build(inputs), 0, 8);
    EXPECT_GT(vision[0], Texel(noon, 0, 8)[0]) << "night vision normalizes brightness while retaining hue";
    EXPECT_GT(vision[0], vision[2]);
    inputs.nightVision = 0.0f;
    inputs.brightness = 1.0f;
    const auto bright = Texel(Build(inputs), 0, 8);
    EXPECT_GT(bright[0], Texel(noon, 0, 8)[0]) << "brightness applies the quartic transfer to each channel";
    EXPECT_GT(bright[2], Texel(noon, 0, 8)[2]);
}

TEST(BedrockLighting, DarknessPulses) {
    perlin::BedrockLightingInputs inputs;
    inputs.brightness = 0.0f;
    const auto noon = Build(inputs);

    inputs.worldTicks = 18000.0;
    inputs.lightningFlash = true;

    inputs = {};
    inputs.brightness = 0.0f;
    inputs.rain = 1.0f;
    inputs.worldTicks = 12500.0;
    inputs.rain = 0.0f;

    inputs = {};
    inputs.brightness = 0.0f;
    inputs.dimension = perlin::Dimension::Nether;

    inputs.dimension = perlin::Dimension::End;
    inputs.worldTicks = 18000.0;
    inputs.rain = inputs.thunder = 1.0f;

    inputs = {};
    inputs.brightness = 0.0f;
    inputs.nightVision = 1.0f;
    inputs.nightVision = 0.0f;
    inputs.brightness = 1.0f;

    inputs.darkness = 1.0f;
    inputs.simulationTick = 0;
    const auto darknessPeak = Texel(Build(inputs), 0, 8);
    inputs.simulationTick = 40;
    const auto darknessTrough = Texel(Build(inputs), 0, 8);
    EXPECT_LT(darknessPeak[0], darknessTrough[0])
        << "darkness pulses with simulation ticks and suppresses brightness gamma";
    EXPECT_EQ(darknessTrough, Texel(noon, 0, 8));

    EXPECT_EQ(perlin::BedrockNightVision(-1), 1.0f)
        << "unlimited and long night vision stay at full strength";
    EXPECT_EQ(perlin::BedrockNightVision(201), 1.0f);
    EXPECT_EQ(perlin::BedrockNightVision(1), 0.7f)
        << "the final ten seconds of night vision use the native sine phase";
    EXPECT_LT(perlin::BedrockNightVision(200), 1.0f);
}

TEST(BedrockLighting, DarknessFades) {
    perlin::BedrockDarknessFade fade;
    fade.Tick(60);
    EXPECT_EQ(fade.At(1.0f), 0.0f) << "the first tick records the fade target";
    for (int ticks = 59; ticks >= 38; --ticks)
        fade.Tick(ticks);
    EXPECT_EQ(fade.At(1.0f), 1.0f) << "darkness ramps in over 22 ticks";
    EXPECT_LT(fade.At(0.5f), 1.0f);
    fade.Tick(22);
    EXPECT_EQ(fade.At(1.0f), 1.0f) << "the final 22 ticks begin the fade-out";
    for (int ticks = 21; ticks >= 11; --ticks)
        fade.Tick(ticks);
    EXPECT_EQ(fade.At(1.0f), 0.5f) << "darkness strength is halved midway through fade-out";
    fade.Tick(-1);
    EXPECT_EQ(fade.At(1.0f), 0.5f) << "refreshing darkness fades from the current strength";
    fade.Tick(0);
    EXPECT_EQ(fade.At(0.5f), 0.0f) << "removing the effect clears both interpolation endpoints";
}

TEST(BedrockLighting, FaceDimming) {
    const glm::vec3 diagonal = glm::normalize(glm::vec3(1.0f, 1.0f, 0.0f));
    EXPECT_NEAR(perlin::BedrockFaceDimming(diagonal, perlin::Dimension::Overworld), std::sqrt(0.68f), 1e-6f)
        << "upward diagonal faces use the weighted length of the normal";
    EXPECT_NEAR(perlin::BedrockFaceDimming(-diagonal, perlin::Dimension::Overworld), std::sqrt(0.305f), 1e-6f)
        << "downward diagonal faces use the negative vertical coefficient";
    EXPECT_NEAR(perlin::BedrockFaceDimming(-diagonal, perlin::Dimension::Nether), std::sqrt(0.585f), 1e-6f)
        << "the Nether uses its own vertical coefficient for angled faces";
}
