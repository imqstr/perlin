#include "client/systems/audio/PlaybackRing.hpp"
#include <gtest/gtest.h>
#include <array>
#include <cstddef>
#include <deque>
#include <random>

TEST(UwpPlaybackRing, KeepsItsOrder) {
    using perlin::audio::PlaybackRing;
    PlaybackRing<3> ring;
    std::deque<std::size_t> queued;
    std::array<bool, 3> busy{};
    std::mt19937 rng(841);
    for (int iteration = 0; iteration < 100000; ++iteration) {
        const auto consume = [&] {
            if (queued.empty())
                return;
            busy[queued.front()] = false;
            queued.pop_front();
        };
        if (rng() % 2 == 0)
            consume();
        const std::size_t observed = queued.size();
        // The endpoint may complete more buffers after GetState returns.
        if (rng() % 3 == 0)
            consume();
        if (ring.CanWrite(observed)) {
            const auto index = ring.Next();
            ASSERT_LT(index, busy.size());
            ASSERT_FALSE(busy[index]);
            ASSERT_LT(queued.size(), busy.size());
            busy[index] = true;
            queued.push_back(index);
            ring.Submitted();
        }
        if (rng() % 71 == 0)
            while (!queued.empty())
                consume();
    }
}
