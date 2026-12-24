#pragma once

namespace perlin {
    // How far the eyes are below the standing height, between two ticks.
    class EyeLevel {
    public:
        void Tick(float target, bool eases) {
            previous = eases ? current : target;
            current = eases ? (target - current) * 0.5f + current : target;
        }
        float Drop(float partialTick) const {
            return previous + (current - previous) * partialTick;
        }

    private:
        float previous = 0.0f, current = 0.0f;
    };
}
