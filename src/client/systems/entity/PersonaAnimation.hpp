#pragma once
#include "client/systems/model/EntityTracker.hpp"
#include "client/systems/model/Molang.hpp"
#include <algorithm>
#include <cmath>

namespace perlin::entity {
    struct PersonaAnimation {
        double lastBlink = 0, blinkEnd = 0;

        float Offset(const PersonaFace& face, uint64_t runtimeId, float life) {
            if (face.frames <= 1)
                return 0;
            life = std::max(0.0f, life);
            if (!face.blinking)
                return std::fmod(std::floor(life * 7), static_cast<float>(face.frames)) / face.frames;

            // Sample the blink condition per pose without advancing the pack's random stream.
            if (life < lastBlink)
                lastBlink = blinkEnd = 0;
            if (life < blinkEnd)
                return 0.5f;
            if (life > lastBlink + 3) {
                molang::Random random;
                random.Seed(runtimeId ^ static_cast<uint64_t>(life * 1000));
                if (life > lastBlink + 3 + random.Unit() * 37) {
                    lastBlink = life;
                    blinkEnd = life + random.Unit() * 0.2;
                    return 0.5f;
                }
            }
            return 0;
        }
    };
}
