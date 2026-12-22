#pragma once

namespace perlin::entity {
    inline constexpr float kBedrockHurtColor[4] = {1.0f, 0.0f, 0.0f, 0.25f};

    constexpr const float* ArmHurtColor(bool bedrockAnimations, bool enabled, bool hurt) {
        return bedrockAnimations && enabled && hurt ? kBedrockHurtColor : nullptr;
    }
}
