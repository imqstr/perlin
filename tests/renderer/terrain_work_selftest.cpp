#include "client/systems/gfx/GreedyRectangles.hpp"
#include "client/systems/renderer/gpu/terrain/TerrainVertexPacking.hpp"
#include "client/systems/renderer/gpu/terrain/TerrainWorkPolicy.hpp"
#include "client/systems/renderer/gpu/terrain/TerrainIndexPattern.hpp"
#include <gtest/gtest.h>
#include <cmath>
#include <limits>
#include <random>
using namespace perlin;
using namespace perlin::gpu;
TEST(TerrainWork, GreedyRectanglesCoverEveryCell) {
    std::mt19937 random(8675309);
    unsigned long long baseline = 0, optimized = 0;
    unsigned improved = 0;
    for (int trial = 0; trial < 20000; ++trial) {
        std::array<uint16_t, 16> cells{};
        std::array<int, 256> material{};
        for (int i = 0; i < 256; ++i) {
            if (random() % 100 < unsigned(35 + trial % 65))
                cells[i / 16] |= uint16_t(1u << (i % 16));
            material[i] = (trial % 3 == 0) ? int(random() % 3) : (trial % 3 == 1 ? i / 64 : 0);
        }
        auto same = [&](int a, int b, int, int) {
            return material[a] == material[b];
        };
        const auto old = mesh::GreedyRectangles(cells, same, false);
        const auto next = mesh::GreedyRectangles(cells, same, true);
        ASSERT_LE(next.count, old.count);
        auto pending = cells;
        for (unsigned i = 0; i < next.count; ++i) {
            const auto r = next.rectangles[i];
            const int x = r.cell % 16, y = r.cell / 16;
            ASSERT_TRUE(r.width);
            ASSERT_TRUE(r.height);
            ASSERT_LE(x + r.width, 16);
            ASSERT_LE(y + r.height, 16);
            for (int dy = 0; dy < r.height; ++dy)
                for (int dx = 0; dx < r.width; ++dx) {
                    const unsigned bit = 1u << (x + dx);
                    ASSERT_TRUE(pending[y + dy] & bit);
                    ASSERT_TRUE(same(r.cell, (y + dy) * 16 + x + dx, dx, dy));
                    pending[y + dy] &= static_cast<uint16_t>(~bit);
                }
        }
        for (auto r : pending)
            ASSERT_FALSE(r);
        baseline += old.count;
        optimized += next.count;
        improved += next.count < old.count;
    }
    EXPECT_TRUE(improved);
}

TEST(TerrainWork, HalfFloats) {
    for (unsigned h = 0; h < 65536; ++h) {
        const int e = (h >> 10) & 31, frac = h & 1023;
        if (e == 31)
            continue;
        float f = e == 0 ? std::ldexp(float(frac), -24) : std::ldexp(float(1024 + frac), e - 25);
        if (h & 0x8000)
            f = -f;
        uint16_t result = 0;
        ASSERT_TRUE(ExactHalf(f, result));
        ASSERT_EQ(result, h);
    }
    Vertex v{};
    v.x = 123.75f;
    v.y = -3.f;
    v.z = 17.f;
    v.rgba = 0x12345678u;
    v.u = 1.25f;
    v.v = 16.f;
    v.light = 0x10203040u;
    std::array<uint8_t, 24> bytes{};
    EXPECT_TRUE(HalfUv(v));
    PackHalfUv(v, bytes.data());
    uint16_t uv[2];
    uint32_t light;
    std::memcpy(uv, bytes.data() + 16, 4);
    std::memcpy(&light, bytes.data() + 20, 4);
    EXPECT_FALSE(std::memcmp(&v, bytes.data(), 16));
    EXPECT_EQ(uv[0], 0x3d00);
    EXPECT_EQ(uv[1], 0x4c00);
    EXPECT_EQ(light, v.light);
    for (float x : {.1f, 65536.f, std::numeric_limits<float>::infinity(),
                    std::numeric_limits<float>::quiet_NaN(), 0x1p-25f}) {
        uint16_t h = 0;
        ASSERT_FALSE(ExactHalf(x, h));
    }
    v.u = 0x1p-24f;
    EXPECT_FALSE(HalfUv(v));
    EXPECT_FALSE(TerrainOcclusionWorthwhile(true, false, 239999, 1280, 720));
    EXPECT_TRUE(TerrainOcclusionWorthwhile(true, false, 307200, 1280, 720));
    EXPECT_TRUE(TerrainOcclusionWorthwhile(true, true, 240000, 1280, 720));
    EXPECT_FALSE(TerrainOcclusionWorthwhile(true, true, 200000, 1280, 720));
    EXPECT_FALSE(TerrainOcclusionWorthwhile(false, true, 5000000, 0, 720));
}

TEST(TerrainWork, LocalRunsMatchTheGlobalIndices) {
    std::mt19937 random(8675309);

    constexpr unsigned corners[] = {0, 1, 2, 0, 2, 3};
    for (unsigned trial = 0; trial < 20000; ++trial) {
        uint32_t first = (random() % 1000000) * 6u;
        uint32_t total = 0, commands = 0;
        const uint32_t runs = 1u + random() % 4;
        for (uint32_t run = 0; run < runs; ++run) {
            uint32_t count = (1u + random() % 100000) * 6u;
            total += count;
            const uint32_t expected = LocalRunCount(count);
            uint32_t emitted = 0;
            while (count) {
                const uint32_t n = LocalRunLength(count), base = LocalVertexBase(first);
                ASSERT_FALSE(n % 6);
                ASSERT_LE(n, kLocalIndexCount);
                ASSERT_FALSE(base % 4);
                // Check both end quads, and a random interior quad.
                for (uint32_t q : {0u, n / 6 - 1, uint32_t(random() % (n / 6))}) {
                    for (unsigned corner : corners) {
                        const uint32_t local = q * 4 + corner;
                        ASSERT_LT(local, 65535);
                        ASSERT_EQ(base + uint16_t(local), (first / 6 + q) * 4 + corner);
                    }
                }
                first += n;
                count -= n;
                ++emitted;
            }
            ASSERT_EQ(emitted, expected);
            commands += emitted;
            first += (random() % 16) * 6;
        }
        ASSERT_LE(commands, LocalRunBound(total, runs));
    }
}
