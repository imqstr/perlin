#pragma once
#include <algorithm>
#include <cmath>

namespace perlin::entity {
    // How a mod makes dropped items lie, spin and wobble.
    struct ItemPhysics {
        float spinSpeed = 8.0f;
        float motionInfluence = 1.0f;
        float airDrag = 3.0f;
        float wobble = 0.35f;
        float yOffset = 0.0f;
    };

    // The turn of one dropped item. It adds up, so a change of speed never makes the item jump.
    struct ItemTumble {
        float spin = 0; // radians
        float sway = 0; // degrees
        double at = -1;

        void advance(const ItemPhysics& physics, float speed, bool airborne, double time) {
            constexpr float kStill = 0.01f, kWidestSway = 25.0f, kSettleSeconds = 0.12f;
            const float seconds = at < 0 ? 0.0f : static_cast<float>(std::clamp(time - at, 0.0, 0.25));
            at = time;
            spin += seconds * (airborne ? physics.spinSpeed * std::exp(-physics.airDrag * 0.05f)
                                        : speed * physics.motionInfluence * 4.0f);
            const float wanted = airborne || speed > kStill ? physics.wobble * kWidestSway : 0.0f;
            const float step = seconds * kWidestSway / kSettleSeconds;
            sway += std::clamp(wanted - sway, -step, step);
        }
    };
}
