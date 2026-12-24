#include "client/systems/gfx/MeshPlaneChannels.hpp"
#include "client/systems/blocks/AnimationFrame.hpp"
#include "client/systems/renderer/gpu/transfer/AtlasMipCache.hpp"
#include "client/systems/renderer/gpu/passes/InstanceCoalescing.hpp"
#include "client/systems/renderer/gpu/transfer/UniformStore.hpp"
#include "client/systems/renderer/RangeAllocator.hpp"
#include <gtest/gtest.h>
#include <random>
using namespace perlin;
namespace {
    struct Draw {
        uint64_t pipeline = 1, uniformChunk = 1, uniformOffset = 0, textures = 1, vertices = 1,
                 vertexOffset = 0, indices = 1, indexOffset = 0, indexType = 1, first = 0, count = 6,
                 instances = 1, instanceOffset = 0;
        uint32_t indirectDraws = 0, countBuffer = 0, instanceCount = 1;
        bool scissor = false, builtinInstances = true, compactParticles = false, cullable = false;
        float bounds[4]{};
        struct {
            int x = 0, y = 0, width = 0, height = 0;
        } rect;
    };
}
TEST(FpsV3, SortKeys) {
    std::mt19937 rng(20261202);
    for (int i = 0; i < 500000; ++i) {
        int16_t at[6], a[6], b[6], other[6], oa[6], ob[6];
        int dx = rng() % 16, dy = rng() % 16;
        for (int k = 0; k < 6; ++k) {
            at[k] = rng() % 256;
            a[k] = oa[k] = int(rng() % 511) - 255;
            b[k] = ob[k] = int(rng() % 511) - 255;
            other[k] = at[k] + dx * a[k] + dy * b[k];
        }
        if (i % 3 == 1)
            ++other[rng() % 6];
        if (i % 3 == 2)
            ++oa[rng() % 6];
        EXPECT_EQ(mesh::ContinueChannels(at, a, b, other, oa, ob, dx, dy), (i % 3 == 0));
    }
}

TEST(FpsV3, UniformRevisions) {
    gpu::UniformStore u;
    conduit::program_info p{32, {{"a", 0, 16}, {"b", 16, 16}}};
    const auto& binder = u.For(p, 0);
    EXPECT_EQ(u.Revision(binder), 0);
    u.Vec4("a", 1, 2, 3, 4);
    auto rev = u.Revision(binder);
    EXPECT_GT(rev, 0);
    u.Vec4("unrelated", 4, 3, 2, 1);
    EXPECT_EQ(u.Revision(binder), rev);
    u.Vec4("a", 1, 2, 3, 4);
    EXPECT_EQ(u.Revision(binder), rev);
    u.SetI("b", 123);
    EXPECT_GT(u.Revision(binder), rev);
    uint8_t actual[32];
    u.Write(binder, actual);
    float f[4] = {1, 2, 3, 4};
    EXPECT_FALSE(std::memcmp(actual, f, 16));
    int n = 123;
    EXPECT_FALSE(std::memcmp(actual + 16, &n, 4));
    for (int i = 20; i < 32; ++i)
        EXPECT_FALSE(actual[i]);
}

TEST(FpsV3, InstancesCoalesce) {
    Draw x, y;
    y.instanceOffset = 160;
    EXPECT_TRUE(gpu::CanCoalesceInstances(x, y, 160));
    y.textures++;
    EXPECT_FALSE(gpu::CanCoalesceInstances(x, y, 160));
    y.textures--;
    x.scissor = y.scissor = true;
    y.rect.x = 1;
    EXPECT_FALSE(gpu::CanCoalesceInstances(x, y, 160));
    y.rect.x = 0;
    y.instanceOffset++;
    EXPECT_FALSE(gpu::CanCoalesceInstances(x, y, 160));
    y.instanceOffset--;
    x.instanceCount = 2;
    y.instanceOffset = 320;
    EXPECT_TRUE(gpu::CanCoalesceInstances(x, y, 160));
    y.indirectDraws = 1;
    EXPECT_FALSE(gpu::CanCoalesceInstances(x, y, 160));
    y.indirectDraws = 0;
    EXPECT_TRUE(gpu::CanCoalesceBuiltinInstances(x, y, 160, true));
    y.builtinInstances = false;
    EXPECT_FALSE(gpu::CanCoalesceBuiltinInstances(x, y, 160, false));
    y.builtinInstances = true;
    y.compactParticles = true;
    EXPECT_FALSE(gpu::CanCoalesceBuiltinInstances(x, y, 160, false));
    y.compactParticles = false;
    x.cullable = y.cullable = true;
    y.bounds[0] = 1;
    EXPECT_FALSE(gpu::CanCoalesceBuiltinInstances(x, y, 160, true));
    EXPECT_TRUE(gpu::CanCoalesceBuiltinInstances(x, y, 160, false));
    y.bounds[0] = 0;
    EXPECT_TRUE(gpu::CanCoalesceBuiltinInstances(x, y, 160, true));
}

TEST(FpsV3, RandomRanges) {
    std::mt19937 rng(20261202);
    // Differential check of every output byte, including low-alpha handling,
    // repeated samples, rounding, and interpolation to the same source frame.
    for (int i = 0; i < 20000; ++i) {
        const size_t bytes = 4 * (1 + i % 33);
        std::vector<uint8_t> a(bytes), b(bytes), dst(bytes), expected(bytes);
        for (size_t c = 0; c < a.size(); ++c) {
            a[c] = rng() % 256;
            b[c] = rng() % 256;
            dst[c] = rng() % 256;
            if (i % 4 == 0 && c % 4 == 3)
                a[c] = rng() % 3;
            if (i % 7 == 0 && c % 4 == 3)
                b[c] = rng() % 3;
        }
        const uint64_t ticks = i < 10000 ? 1 + rng() % 20 : i < 15000 ? 16383 + rng() % 3 : 1 + rng() % 65536;
        const uint64_t sub = rng() % ticks;
        const auto* next = i % 5 == 0 ? a.data() : b.data();
        for (size_t c = 0; c < a.size(); c += 4) {
            if (!sub)
                std::memcpy(expected.data() + c, a.data() + c, 4);
            else if (a[c + 3] <= 2 || next[c + 3] <= 2)
                std::memcpy(expected.data() + c, (a[c + 3] <= 2 ? next : a.data()) + c, 4);
            else
                for (size_t k = c; k < c + 4; ++k)
                    expected[k] =
                        static_cast<uint8_t>((a[k] * (ticks - sub) + next[k] * sub + ticks / 2) / ticks);
        }
        if (i % 3 == 0)
            dst = expected;
        const bool changed = dst != expected;
        EXPECT_EQ(UpdateAnimationFrame(dst.data(), a.data(), next, a.size(), ticks, sub), changed);
        EXPECT_EQ(dst, expected);
        EXPECT_FALSE(UpdateAnimationFrame(dst.data(), a.data(), next, a.size(), ticks, sub));
    }
}

TEST(FpsV3, AnimatedMips) {
    gpu::AnimatedMipCache cache(4096, 2);
    const gpu::TileMips first{{1, 2, 3, 4}, {5}}, second{{4, 3, 2, 1}, {5}};
    EXPECT_EQ(cache.Get(1,
                        [&] {
                            return first;
                        }),
              first);
    EXPECT_EQ(cache.Get(2,
                        [&] {
                            return second;
                        }),
              second);
    EXPECT_TRUE(cache.Find(1));
    EXPECT_EQ(*cache.Find(1), first);
    EXPECT_EQ((*cache.Find(1))[1], (*cache.Find(2))[1]);
    EXPECT_EQ(cache.Get(3,
                        [&] {
                            return first;
                        }),
              first);
    EXPECT_FALSE(cache.Find(1)); // eviction must force a full upload, not reuse stale bytes
    cache.clear();
    EXPECT_FALSE(cache.Find(2));
}

TEST(FpsV3, BestFit) {
    RangeAllocator arena(128);
    uint32_t o;
    EXPECT_EQ(arena.BestFitSize(32), 128);
    EXPECT_TRUE(arena.Alloc(32, o));
    EXPECT_EQ(o, 0);
    EXPECT_TRUE(arena.Alloc(32, o));
    EXPECT_EQ(o, 32);
    arena.Free(0, 32);
    EXPECT_EQ(arena.BestFitSize(32), 32);
    EXPECT_EQ(arena.BestFitSize(33), 64);
}
