#pragma once

#include "client/systems/gfx/Lightmap.hpp"
#include "world/level/Dimension.hpp"

#include <glm/geometric.hpp>

namespace perlin {
    constexpr float BedrockVerticalFaceDimming(Dimension dimension, bool up) {
        return dimension == Dimension::Nether ? 0.9f : up ? 1.0f : 0.5f;
    }

    inline float BedrockFaceDimming(glm::vec3 unitNormal, Dimension dimension) {
        const glm::vec3 dimming(0.6f, BedrockVerticalFaceDimming(dimension, unitNormal.y > 0.0f), 0.8f);
        return glm::length(unitNormal * dimming);
    }

    struct BedrockSky {
        float angle;
        glm::vec4 horizon;
    };
    BedrockSky SampleBedrockSky(double ticks);

    struct BedrockLightingInputs {
        Dimension dimension = Dimension::Overworld;
        double worldTicks = 6000.0;
        uint64_t simulationTick = 0;
        float rain = 0.0f;
        float thunder = 0.0f;
        float brightness = 0.5f;
        float nightVision = 0.0f;
        float darkness = 0.0f;
        float partialTick = 0.0f;
        bool lightningFlash = false;
    };

    class BedrockDarknessFade {
    public:
        void Tick(int remainingTicks);
        float At(float partialTick) const;

    private:
        int elapsed = 0;
        bool target = false;
        float start = 0.0f;
        float previous = 0.0f;
        float current = 0.0f;
    };

    float BedrockNightVision(int remainingTicks);

    // What the lightmap depends on. It stands still for most of the day and of the night.
    struct BedrockLightmapParams {
        float skyBase = 1.0f, warmScale = 1.0f, horizonMix = 0.0f;
        glm::vec3 horizon{0.0f};
        float nightVision = 0.0f, pulse = 0.0f, gamma = 0.0f;
        bool flash = false, nether = false;
        bool operator==(const BedrockLightmapParams&) const = default;
    };
    BedrockLightmapParams ResolveBedrockLightmap(const BedrockLightingInputs& inputs);
    void BuildBedrockLightmap(const BedrockLightmapParams& params, uint8_t out[kLightmapBytes]);
}
