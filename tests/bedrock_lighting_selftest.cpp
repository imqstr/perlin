#include "client/systems/gfx/BedrockLighting.hpp"

#include <array>
#include <cmath>
#include <cstdio>

namespace {
    using Lightmap = std::array<uint8_t, perlin::kLightmapBytes>;

    std::array<uint8_t, 4> Texel(const Lightmap& map, int sky, int block) {
        const auto i = (sky * perlin::kLightmapSize + block) * 4;
        return {map[i], map[i + 1], map[i + 2], map[i + 3]};
    }

    Lightmap Build(const perlin::BedrockLightingInputs& inputs) {
        Lightmap map;
        perlin::BuildBedrockLightmap(inputs, map.data());
        return map;
    }
}

int main() {
    int failures = 0;
    const auto check = [&](bool ok, const char* message) {
        if (!ok) {
            std::fprintf(stderr, "%s\n", message);
            ++failures;
        }
    };

    const auto sky = perlin::SampleBedrockSky(6000);
    check(sky.angle == 0.0f && sky.horizon.a == 0.0f, "noon has no horizon glow");
    check(perlin::SampleBedrockSky(-6000).angle == perlin::SampleBedrockSky(18000).angle,
          "negative world times wrap to the same sky");
    perlin::BedrockLightingInputs inputs;
    inputs.brightness = 0.0f;
    const auto noon = Build(inputs);
    check(Texel(noon, 0, 0) == std::array<uint8_t, 4>{14, 14, 14, 255},
          "the raster pipeline applies both ambient passes");
    check(Texel(noon, 15, 0) == std::array<uint8_t, 4>{250, 250, 250, 255},
          "daylight composes to the native byte range");
    check(Texel(noon, 0, 8) == std::array<uint8_t, 4>{98, 79, 54, 255},
          "block light composes independent red, green and blue curves");

    inputs.worldTicks = 18000.0;
    const auto night = Build(inputs);
    check(Texel(night, 15, 0) == std::array<uint8_t, 4>{42, 42, 71, 255},
          "midnight uses the native sky floor and blue tint");
    check(Texel(night, 0, 8) == Texel(noon, 0, 8), "the time of day does not change block-only light");
    inputs.lightningFlash = true;
    const auto flash = Build(inputs);
    check(Texel(flash, 15, 0)[2] == Texel(noon, 15, 0)[2] && Texel(flash, 15, 0)[0] > Texel(night, 15, 0)[0],
          "the lightning sky branch uses unscaled sky light");

    inputs = {};
    inputs.brightness = 0.0f;
    inputs.rain = 1.0f;
    const auto rain = Build(inputs);
    check(Texel(rain, 15, 0)[0] < Texel(noon, 15, 0)[0], "rain attenuates daylight");
    inputs.worldTicks = 12500.0;
    inputs.rain = 0.0f;
    const auto twilight = Texel(Build(inputs), 15, 0);
    check(twilight[0] > twilight[1], "the horizon contributes warm color");

    inputs = {};
    inputs.brightness = 0.0f;
    inputs.dimension = perlin::Dimension::Nether;
    const auto nether = Build(inputs);
    check(Texel(nether, 0, 0) == std::array<uint8_t, 4>{61, 76, 68, 255},
          "the Nether uses its own ambient color");
    check(Texel(nether, 15, 8) == Texel(nether, 0, 8), "the Nether ignores sky levels");

    inputs.dimension = perlin::Dimension::End;
    const auto end = Build(inputs);
    inputs.worldTicks = 18000.0;
    inputs.rain = inputs.thunder = 1.0f;
    check(Build(inputs) == end, "the End uses a fixed celestial angle without weather");

    inputs = {};
    inputs.brightness = 0.0f;
    inputs.nightVision = 1.0f;
    const auto vision = Texel(Build(inputs), 0, 8);
    check(vision[0] > Texel(noon, 0, 8)[0] && vision[0] > vision[2],
          "night vision normalizes brightness while retaining hue");
    inputs.nightVision = 0.0f;
    inputs.brightness = 1.0f;
    const auto bright = Texel(Build(inputs), 0, 8);
    check(bright[0] > Texel(noon, 0, 8)[0] && bright[2] > Texel(noon, 0, 8)[2],
          "brightness applies the quartic transfer to each channel");

    inputs.darkness = 1.0f;
    inputs.simulationTick = 0;
    const auto darknessPeak = Texel(Build(inputs), 0, 8);
    inputs.simulationTick = 40;
    const auto darknessTrough = Texel(Build(inputs), 0, 8);
    check(darknessPeak[0] < darknessTrough[0] && darknessTrough == Texel(noon, 0, 8),
          "darkness pulses with simulation ticks and suppresses brightness gamma");

    check(perlin::BedrockNightVision(-1) == 1.0f && perlin::BedrockNightVision(201) == 1.0f,
          "unlimited and long night vision stay at full strength");
    check(perlin::BedrockNightVision(1) == 0.7f && perlin::BedrockNightVision(200) < 1.0f,
          "the final ten seconds of night vision use the native sine phase");

    perlin::BedrockDarknessFade fade;
    fade.Tick(60);
    check(fade.At(1.0f) == 0.0f, "the first tick records the fade target");
    for (int ticks = 59; ticks >= 38; --ticks)
        fade.Tick(ticks);
    check(fade.At(1.0f) == 1.0f && fade.At(0.5f) < 1.0f, "darkness ramps in over 22 ticks");
    fade.Tick(22);
    check(fade.At(1.0f) == 1.0f, "the final 22 ticks begin the fade-out");
    for (int ticks = 21; ticks >= 11; --ticks)
        fade.Tick(ticks);
    check(fade.At(1.0f) == 0.5f, "darkness strength is halved midway through fade-out");
    fade.Tick(-1);
    check(fade.At(1.0f) == 0.5f, "refreshing darkness fades from the current strength");
    fade.Tick(0);
    check(fade.At(0.5f) == 0.0f, "removing the effect clears both interpolation endpoints");

    const glm::vec3 diagonal = glm::normalize(glm::vec3(1.0f, 1.0f, 0.0f));
    check(std::abs(perlin::BedrockFaceDimming(diagonal, perlin::Dimension::Overworld) - std::sqrt(0.68f)) <
              1e-6f,
          "upward diagonal faces use the weighted length of the normal");
    check(std::abs(perlin::BedrockFaceDimming(-diagonal, perlin::Dimension::Overworld) - std::sqrt(0.305f)) <
              1e-6f,
          "downward diagonal faces use the negative vertical coefficient");
    check(std::abs(perlin::BedrockFaceDimming(-diagonal, perlin::Dimension::Nether) - std::sqrt(0.585f)) <
              1e-6f,
          "the Nether uses its own vertical coefficient for angled faces");

    return failures != 0;
}
