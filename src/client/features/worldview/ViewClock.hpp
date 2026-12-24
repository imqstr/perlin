#pragma once

namespace perlin::worldview {
    // 20 Hz for what only this client sees: hand, HUD, weather and particles. Movement has its own clock.
    class ViewClock {
    public:
        int advance(float seconds) {
            pending += seconds * 20.0f;
            int ticks = 0;
            for (; pending >= 1.0; pending -= 1.0) {
                ++ticks;
            }
            return ticks;
        }
        float partialTick() const {
            return static_cast<float>(pending);
        }

    private:
        double pending = 0.0;
    };
}
