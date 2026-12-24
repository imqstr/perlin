#pragma once
#include <cstddef>
#include <cstdint>
#include <deque>
#include <utility>

namespace perlin::movement {
    // The last ticks that were simulated ahead of the server, oldest first.
    template <class Tick> struct TickHistory {
        static constexpr size_t kLimit = 200;

        std::deque<Tick> ticks;

        void record(Tick tick) {
            ticks.push_back(std::move(tick));
            if (ticks.size() > kLimit) {
                ticks.pop_front();
            }
        }

        // Forgets everything before the stamp and returns its tick, if it is still known.
        Tick* rewind(uint64_t stamp) {
            while (!ticks.empty() && ticks.front().tick < stamp) {
                ticks.pop_front();
            }
            return ticks.empty() || ticks.front().tick != stamp ? nullptr : &ticks.front();
        }
    };
}
