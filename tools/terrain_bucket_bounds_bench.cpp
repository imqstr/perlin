#include "client/systems/renderer/gpu/terrain/NearStreamPlan.hpp"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <random>
#include <vector>
struct Record {
    float minX, minY, minZ, maxX, maxY, maxZ;
    uint32_t bucket;
    uint32_t flags = 0, faces[7]{6}, rest[5]{};
};
using perlin::gpu::NearStreamPlan;
int main() {
    constexpr unsigned pages = 40, buckets = pages * 3, frames = 600;
    std::vector<Record> records;
    std::mt19937 rng(38498);
    for (unsigned b = 0; b < buckets; ++b) {
        const float cx = float(int(b / 3 % 8) - 4) * 128, cz = float(int(b / 24) - 2) * 128;
        for (unsigned i = 0; i < 1600; ++i) {
            float x = cx + float(rng() % 128), z = cz + float(rng() % 128), y = float(int(rng() % 160) - 32);
            records.push_back({x, y, z, x + 16, y + 16, z + 16, b});
        }
    }
    std::shuffle(records.begin(), records.end(), rng);
    const auto span = std::span<const Record>(records);
    NearStreamPlan oldPlan, newPlan;
    std::vector<std::pair<int, perlin::gpu::RecordBlock>> blocks;
    for (uint32_t i = 0; i < span.size(); ++i)
        blocks.push_back({0, perlin::gpu::SummarizeRecords(span.subspan(i, 1), i)});
    auto t0 = std::chrono::steady_clock::now();
    newPlan.Rebuild(blocks, span.size(), buckets, 3, 0);
    auto t1 = std::chrono::steady_clock::now();
    std::vector<unsigned> expected;
    expected.reserve(frames * buckets / 3);
    auto run = [&](bool cached) {
        uint64_t hash = 0;
        auto start = std::chrono::steady_clock::now();
        for (unsigned i = 0; i < frames; ++i) {
            float cam[3] = {float(i % 180) - 90, 64.f, float(i % 130) - 65};
            auto& p = cached ? newPlan : oldPlan;
            if (cached)
                p.Update(span, cam, true);
            else
                p.BuildUncached(span, blocks, cam, buckets, 3, 0, true);
            for (unsigned b = 0; b < buckets; b += 3) {
                unsigned v = unsigned(p.Near(b)) | unsigned(p.Far(b)) * 2;
                if (cached) {
                    if (expected[i * (buckets / 3) + b / 3] != v)
                        std::abort();
                } else
                    expected.push_back(v);
                hash = hash * 31 + v;
            }
        }
        auto end = std::chrono::steady_clock::now();
        printf("%s %.3f ms total checksum %llu\n", cached ? "cached" : "uncached",
               std::chrono::duration<double, std::milli>(end - start).count(), (unsigned long long)hash);
    };
    printf("records %zu frames %u build %.3f ms\n", records.size(), frames,
           std::chrono::duration<double, std::milli>(t1 - t0).count());
    run(false);
    run(true);
}
