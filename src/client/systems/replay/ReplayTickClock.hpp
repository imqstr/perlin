#pragma once
#include <algorithm>
#include <cmath>

namespace perlin::replay {
    class ReplayTickClock {
    public:
        static constexpr double tickMs = 50.0;
        void Reset(double targetMs) {
            currentMs = std::max(0.0, targetMs);
            nextTickMs = (std::floor(currentMs / tickMs) + 1.0) * tickMs;
        }
        template <class Advance, class Tick> void AdvanceTo(double targetMs, Advance&& advance, Tick&& tick) {
            if (targetMs <= currentMs)
                return;
            // Run a tick at the exact boundary before the caller dispatches
            // the packet at that timestamp.
            while (nextTickMs <= targetMs) {
                advance(nextTickMs - currentMs);
                currentMs = nextTickMs;
                tick();
                nextTickMs += tickMs;
            }
            if (targetMs > currentMs) {
                advance(targetMs - currentMs);
                currentMs = targetMs;
            }
        }
        double Partial() const {
            return std::clamp(1.0 - (nextTickMs - currentMs) / tickMs, 0.0, 1.0);
        }

    private:
        double currentMs = 0.0;
        double nextTickMs = tickMs;
    };
}
