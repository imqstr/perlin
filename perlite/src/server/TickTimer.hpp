#pragma once
#include <chrono>
#include <cstdint>
#include <utility>
#include <vector>

namespace perlin::server {
    // Times the steps of a tick, so that a slow one leaves its cause in the log: past 250 ms, at most
    // every ten seconds, or past 50 ms with PERLITE_TICK_PROFILE set.
    class TickTimer {
    public:
        TickTimer();

        void Mark(const char* step);
        void Report(uint64_t tick) const;

    private:
        using Clock = std::chrono::steady_clock;

        Clock::time_point first, last;
        std::vector<std::pair<const char*, double>> steps;
    };
}
