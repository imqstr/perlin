#pragma once
#include <algorithm>
#include <cstdint>

namespace perlin::server {
    class PlayerList;

    struct WorldClock {
        static constexpr int64_t kDay = 24000;

        uint64_t tick = 0;
        int64_t dayTime = 6000;

        int64_t TimeOfDay() const {
            return dayTime % kDay;
        }
        // The time as the protocol carries it.
        int32_t WireTime() const {
            return static_cast<int32_t>(dayTime % 2147483647);
        }
        // Moves the time of day and tells the players.
        void SetDayTime(int64_t ticks, const PlayerList& players);
    };
}
