#include "client/systems/renderer/gpu/passes/RecentSkinJobs.hpp"
#include <gtest/gtest.h>
#include <array>
#include <cstdint>
#include <deque>
#include <random>
#include <vector>

namespace {
    struct Slice {
        const uint8_t* data = nullptr;
        uint64_t offset = 0;
    };
}
TEST(SkinPalette, ReusesRecentPalettesOnly) {
    perlin::gpu::RecentBonePalettes<Slice> cache;
    perlin::gpu::SkinPoseBytes poses;
    std::mt19937 rng(74129);
    uint64_t original = 0, uploaded = 0, hits = 0;
    for (int frame = 0; frame < 1000; ++frame) {
        cache.Reset();
        poses.Reset();
        // Deque-owned allocations stay live until the next frame, like the ring.
        std::deque<std::vector<uint8_t>> ring;
        std::array<std::vector<uint8_t>, 12> palettes;
        for (auto& v : palettes) {
            v.resize((1 + rng() % 32) * 64);
            for (auto& byte : v)
                byte = static_cast<uint8_t>(rng());
        }
        for (unsigned i = 0; i < 100; ++i) {
            const unsigned n = i % 5 == 0 ? rng() % palettes.size() : (i / 5) % 6;
            auto bytes = palettes[n]; // same content, different caller address
            if (i % 17 == 0)
                bytes[rng() % bytes.size()] ^= 1;
            original += bytes.size();
            auto match = cache.Find(poses, bytes.data(), bytes.size());
            auto found = match.slice;
            if (found.data) {
                ++hits;
                EXPECT_EQ(std::memcmp(found.data, bytes.data(), bytes.size()), 0);
                EXPECT_LT(found.offset, ring.size());
                EXPECT_EQ(ring[found.offset], bytes);
            } else {
                uploaded += bytes.size();
                ring.push_back(bytes);
                cache.Remember({ring.back().data(), ring.size() - 1},
                               poses.Append(bytes.data(), bytes.size()), bytes.size());
            }
        }
        cache.Reset();
        poses.Reset();
        EXPECT_FALSE(cache.Find(poses, palettes[0].data(), palettes[0].size()).slice.data);
    }
    EXPECT_GT(hits, 0);
    EXPECT_LT(uploaded, original);
}

TEST(SkinPalette, RemembersTheMappedCopy) {
    perlin::gpu::RecentBonePalettes<Slice> cache;
    perlin::gpu::SkinPoseBytes poses;
    std::array<uint8_t, 64> cpu{}, mapped{};
    cpu.fill(11);
    mapped.fill(11);
    const auto offset = poses.Append(cpu.data(), cpu.size());
    cache.Remember({mapped.data(), 0}, offset, cpu.size());
    mapped.fill(99);
    EXPECT_EQ(cache.Find(poses, cpu.data(), cpu.size()).slice.data, mapped.data());
    EXPECT_FALSE(cache.Find(poses, mapped.data(), mapped.size()).slice.data);
}
