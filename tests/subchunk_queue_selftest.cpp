#include "client/systems/multiplayer/bedrock/SubChunkQueue.hpp"
#include <chrono>
#include <cstdio>
#include <random>
#include <set>

using Queue = perlin::bedrock::SubChunkQueue;
using Key = Queue::Key;

int main() {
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
        queue.SetCenter(cx, cz);
        const auto prune = [step](const Key& k) {
            return (std::get<2>(k) + step) % 11 == 0 || std::get<1>(k) == step % 8;
        };
        queue.EraseIf(prune);
        std::erase_if(reference, prune);
        const auto rank = [=](Key key) {
            const auto [dim, x, y, z] = key;
            return std::tuple{(x - cx) * (x - cx) + (z - cz) * (z - cz), dim, x, z, y};
        };
        if (queue.size() != reference.size())
            return 1;
        for (int i = 0; i < 80 && !reference.empty(); ++i) {
            auto best = std::ranges::min_element(reference, {}, rank);
            if (queue.empty() || queue.front() != *best)
                return 2;
            reference.erase(best);
            queue.pop();
        }
    }
    queue.clear();
    if (!queue.empty() || queue.size())
        return 3;
    queue.SetCenter(INT32_MIN, INT32_MIN);
    queue.push({0, INT32_MAX, 0, INT32_MAX});
    queue.push({0, INT32_MAX, 0, INT32_MIN});
    if (std::get<3>(queue.front()) != INT32_MIN)
        return 4;
    queue.clear();
    for (int x = -16; x <= 16; ++x)
        for (int z = -16; z <= 16; ++z)
            for (int y = -4; y < 20; ++y)
                queue.push({0, x, y, z});
    const auto start = std::chrono::steady_clock::now();
    int checksum = 0;
    for (int i = 0; i < 100; ++i) {
        queue.SetCenter(i % 17 - 8, i % 11 - 5);
        checksum += std::get<1>(queue.front());
    }
    std::printf("%zu slots, 100 center changes in %.3f ms (checksum %d)\n", queue.size(),
                std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count(),
                checksum);
}
