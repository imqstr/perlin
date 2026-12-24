#include "client/systems/multiplayer/bedrock/SubChunkQueue.hpp"
#include <gtest/gtest.h>
#include <tuple>
#include <chrono>
#include <random>
#include <set>

using Queue = perlin::bedrock::SubChunkQueue;
using Key = Queue::Key;

TEST(SubchunkQueue, VisitsTheNearestFirst) {
    Queue queue;
    std::set<Key> reference;
    std::mt19937 rng(42);
    auto insert = [&](Key key) {
        queue.push(key);
        reference.insert(key);
    };
    for (int step = 0; step < 200; ++step) {
        int cx = static_cast<int>(rng() % 32) - 16;
        int cz = static_cast<int>(rng() % 32) - 16;
        for (int i = 0; i < 100; ++i) {
            Key key{static_cast<int>(rng() % 3), static_cast<int>(rng() % 16) - 8,
                    static_cast<int>(rng() % 32) - 8, static_cast<int>(rng() % 16) - 8};
            insert(key);
            insert(key);
        }
        queue.setCenter(cx, cz);
        const auto prune = [step](const Key& k) {
            return (k.y + step) % 11 == 0 || k.x == step % 8;
        };
        queue.eraseIf(prune);
        std::erase_if(reference, prune);
        const auto rank = [=](Key key) {
            const auto [dim, x, y, z] = key;
            return std::tuple{(x - cx) * (x - cx) + (z - cz) * (z - cz), dim, x, z, y};
        };
        ASSERT_EQ(queue.size(), reference.size());
        for (int i = 0; i < 80 && !reference.empty(); ++i) {
            auto best = std::ranges::min_element(reference, {}, rank);
            ASSERT_FALSE(queue.empty());
            ASSERT_EQ(queue.front(), *best);
            reference.erase(best);
            queue.pop();
        }
    }
}

TEST(SubchunkQueue, HandlesTheFarthestCoordinates) {
    Queue queue;
    EXPECT_TRUE(queue.empty());
    EXPECT_FALSE(queue.size());
    queue.setCenter(INT32_MIN, INT32_MIN);
    queue.push({0, INT32_MAX, 0, INT32_MAX});
    queue.push({0, INT32_MAX, 0, INT32_MIN});
    EXPECT_EQ(queue.front().z, INT32_MIN);
    queue.clear();
}
