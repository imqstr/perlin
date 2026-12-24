#pragma once

#include <algorithm>

namespace perlin::hand {
    inline int ModifiedSwingTicks(int itemTicks, int fastAmplifier, int slowAmplifier) {
        if (fastAmplifier >= 0)
            return itemTicks - fastAmplifier - 1;
        if (slowAmplifier >= 0)
            return itemTicks + 2 * slowAmplifier + 2;
        return itemTicks;
    }

    inline int SwingTicks(int itemTicks, int fastAmplifier, int slowAmplifier) {
        const int ticks = ModifiedSwingTicks(itemTicks, fastAmplifier, slowAmplifier);
        return fastAmplifier >= 0 ? std::max(1, ticks) : ticks;
    }

    struct SwingClock {
        bool swinging = false;
        bool offhand = false;
        int time = 0;

        // A swing starts over only from its second half on.
        bool begin(int duration, bool off) {
            if (swinging && time < duration / 2 && time >= 0)
                return false;
            time = -1;
            swinging = true;
            offhand = off;
            return true;
        }

        void tick(int duration) {
            swinging = swinging && ++time < duration;
            if (!swinging)
                time = 0;
        }
    };

    struct Swing : SwingClock {
        int duration = 6;
        float anim = 0, oAnim = 0;

        void Start(bool off = false) {
            const bool before = offhand;
            if (begin(duration, off) && before != off)
                oAnim = anim = 0.0f;
        }

        void Tick(int ticks) {
            tick(ticks);
            if (ticks <= 0) {
                duration = 1;
                anim = oAnim = 0.0f;
                return;
            }
            duration = ticks;
            oAnim = anim;
            anim = swinging ? static_cast<float>(time) / static_cast<float>(duration) : 0.0f;
        }

        float Progress(float partial) const {
            float d = anim - oAnim;
            // Only a reset to zero wraps the swing. A duration change can also
            // reduce the phase, but interpolating through 1 would overshoot it.
            if (d < 0.0f && anim == 0.0f)
                d += 1.0f;
            return oAnim + d * partial;
        }
    };
}
