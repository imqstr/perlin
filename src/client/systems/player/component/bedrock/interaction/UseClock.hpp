#pragma once
#include <chrono>
#include <cstdint>

namespace perlin::interaction {
    struct UseClock {
        using Time = std::chrono::steady_clock::time_point;
        static constexpr double kRepeatSeconds = 0.2;
        static constexpr std::chrono::milliseconds kAirUseDelay{200};

        uint64_t tick = 0;
        Time frame{};
        Time nextAirUse{};
        double sinceUse = 0.0;

        bool airUseReady() const {
            return frame >= nextAirUse;
        }
        void delayAirUse() {
            nextAirUse = frame + kAirUseDelay;
        }
    };
}
