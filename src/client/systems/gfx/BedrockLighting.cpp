#include "client/systems/gfx/BedrockLighting.hpp"
#include "world/movement/SineTable.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <numbers>

namespace perlin {
    namespace {
        constexpr float Pi = std::numbers::pi_v<float>;
        constexpr std::array<uint32_t, kLightmapSize> kDimensionRamp = {
            0x00000000, 0x3c8fb823, 0x3d17b426, 0x3d70f0f0, 0x3daaaaaa, 0x3de38e3b, 0x3e124923, 0x3e37cb7e,
            0x3e638e3b, 0x3e8ba2ea, 0x3eaaaaab, 0x3ed097b5, 0x3f000001, 0x3f1e79e8, 0x3f471c71, 0x3f800000,
        };

        float TableSin(float radians, float phase = 0.0f) {
            using namespace physics::bds;
            return CurrentSineEntry(SineIndex(detail::Round(detail::Round(radians * 10430.378f) + phase)));
        }

        float CelestialAngle(double ticks) {
            double timeOfDay = std::fmod(ticks, kTicksPerDay);
            if (timeOfDay < 0.0)
                timeOfDay += kTicksPerDay;
            float angle = static_cast<float>(timeOfDay) / kTicksPerDay - 0.25f;
            if (angle < 0.0f)
                angle += 1.0f;
            const float eased = 1.0f - (TableSin(Pi * angle, 16384.0f) + 1.0f) * 0.5f;
            return angle + (eased - angle) / 3.0f;
        }

        glm::vec4 HorizonColor(float angle) {
            const float height = TableSin((angle * Pi) + (angle * Pi), 16384.0f);
            if (std::abs(height) > 0.4f)
                return glm::vec4(0.0f);
            const float phase = height / 0.4f * 0.5f + 0.5f;
            const float opacity = 1.0f - (1.0f - TableSin(phase * Pi)) * 0.99f;
            return {phase * 0.3f + 0.7f, phase * phase * 0.7f + 0.2f, 0.2f, opacity * opacity};
        }

        glm::vec3 BlockColor(float level) {
            const float red = 1.6f * level;
            const float green = ((red * 0.6f + 0.4f) * 0.6f + 0.4f) * red;
            const float blue = (red * red * 0.6f + 0.4f) * red;
            return {red, green, blue};
        }

        glm::vec3 ApplyVision(glm::vec3 color, float nightVision, float darknessPulse, float gamma) {
            if (nightVision > 0.0f) {
                const float maxChannel = std::max({color.r, color.g, color.b});
                color = glm::mix(color, color * (1.0f / maxChannel), nightVision);
            }
            color = glm::clamp(color - glm::vec3(darknessPulse), 0.0f, 1.0f);
            const glm::vec3 inverse = glm::vec3(1.0f) - color;
            return glm::mix(color, glm::vec3(1.0f) - (inverse * inverse * inverse * inverse), gamma);
        }
    }

    BedrockSky SampleBedrockSky(double ticks) {
        const float angle = CelestialAngle(ticks);
        return {angle * (2.0f * Pi), HorizonColor(angle)};
    }

    void BedrockDarknessFade::Tick(int remainingTicks) {
        if (remainingTicks == 0) {
            *this = {};
            return;
        }

        constexpr int paddingTicks = 22;
        previous = current;
        const bool active = remainingTicks == -1 || remainingTicks > paddingTicks;
        if (active == target) {
            elapsed = std::min(paddingTicks, elapsed + 1);
        } else {
            target = active;
            elapsed = 0;
            start = current;
        }
        const float amount = static_cast<float>(elapsed) / paddingTicks;
        const float end = target ? 1.0f : 0.0f;
        current = (end - start) * amount + start;
    }

    float BedrockDarknessFade::At(float partialTick) const {
        return (current - previous) * partialTick + previous;
    }

    float BedrockNightVision(int remainingTicks) {
        return remainingTicks == -1 || remainingTicks > 200
                   ? 1.0f
                   : TableSin((static_cast<float>(remainingTicks) - 1.0f) * Pi * 0.2f) * 0.3f + 0.7f;
    }

    BedrockLightmapParams ResolveBedrockLightmap(const BedrockLightingInputs& inputs) {
        const bool end = inputs.dimension == Dimension::End;
        const float angle = end ? 0.0f : CelestialAngle(inputs.worldTicks);
        const float daylight = std::clamp(2.0f * std::cos(angle * (2.0f * Pi)) + 0.2f, 0.0f, 1.0f);
        const float storm =
            end ? 1.0f : (1.0f - inputs.rain * (5.0f / 16.0f)) * (1.0f - inputs.thunder * (5.0f / 16.0f));
        const float daylightAfterWeather = 0.8f * daylight * storm + 0.2f;
        const glm::vec4 horizon = HorizonColor(angle);
        BedrockLightmapParams params;
        params.horizon = glm::vec3(horizon);
        params.horizonMix = 0.3f * horizon.a;
        params.skyBase = daylightAfterWeather * 0.95f + 0.05f;
        params.warmScale = daylightAfterWeather * 0.65f + 0.35f;
        params.flash = inputs.lightningFlash && !end;
        params.nether = inputs.dimension == Dimension::Nether;
        const float pulsePhase =
            (static_cast<float>(inputs.simulationTick) - inputs.partialTick) * 0.07853982f;
        params.pulse =
            std::max(0.0f, std::cos(pulsePhase) * (params.nether ? 0.2f : 0.45f) * inputs.darkness);
        params.gamma = std::max(0.0f, inputs.brightness - inputs.darkness);
        params.nightVision = inputs.nightVision;
        return params;
    }

    void BuildBedrockLightmap(const BedrockLightmapParams& params, uint8_t out[kLightmapBytes]) {
        const glm::vec3 skyScale(params.warmScale, params.warmScale, 1.0f);
        std::array<glm::vec3, kLightmapSize> emission;
        for (int block = 0; block < kLightmapSize; ++block)
            emission[block] = BlockColor(std::bit_cast<float>(kDimensionRamp[block]));

        for (int sky = 0; sky < kLightmapSize; ++sky) {
            const float level = std::bit_cast<float>(kDimensionRamp[sky]);
            const glm::vec3 skyColor = (params.flash ? glm::vec3(level)
                                                     : glm::mix(glm::vec3(params.skyBase * level),
                                                                params.horizon * level, params.horizonMix)) *
                                       skyScale;
            for (int block = 0; block < kLightmapSize; ++block) {
                const glm::vec3 colorBeforeVision =
                    params.nether ? emission[block] * 0.75f + glm::vec3(0.22f, 0.28f, 0.25f)
                                  : (emission[block] + skyColor) * 0.96f + glm::vec3(0.03f);
                const glm::vec3 adjusted =
                    ApplyVision(colorBeforeVision, params.nightVision, params.pulse, params.gamma);
                const glm::vec3 color = glm::clamp(adjusted * 0.96f + glm::vec3(0.03f), 0.0f, 1.0f);
                uint8_t* texel = out + (sky * kLightmapSize + block) * 4;
                for (int channel = 0; channel < 3; ++channel)
                    texel[channel] = static_cast<uint8_t>(color[channel] * 255.0f);
                texel[3] = 255;
            }
        }
    }
}
