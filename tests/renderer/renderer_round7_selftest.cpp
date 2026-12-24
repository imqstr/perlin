#include "client/systems/renderer/gpu/terrain/TerrainRecordSummary.hpp"
#include "client/systems/renderer/gpu/terrain/TerrainProbeCache.hpp"
#include "client/systems/renderer/gpu/terrain/TerrainVertexPacking.hpp"
#include "client/systems/renderer/gpu/passes/SkinWorkPolicy.hpp"
#include "client/systems/renderer/gpu/passes/PostEffectPlan.hpp"
#include <gtest/gtest.h>
#include <algorithm>
#include <array>
#include <limits>
#include <random>
#include <utility>
#include <vector>

using namespace perlin;
using namespace perlin::gpu;
namespace {
    using Run = std::pair<uint32_t, uint32_t>;
    using Runs = std::vector<Run>;
    using Faces = std::array<uint32_t, 7>;

    // Model the original contiguous index runs, including empty face groups.
    Runs reference(const Faces& faces, uint32_t mask, uint32_t first) {
        Runs out;
        for (uint32_t i = 0; i < faces.size(); ++i) {
            uint32_t n = faces[i];
            if (n && (mask & (1u << i))) {
                if (!out.empty() && out.back().first + out.back().second == first)
                    out.back().second += n;
                else
                    out.emplace_back(first, n);
            }
            first += n;
        }
        return out;
    }
    // Mirrors the shader's two shortcuts; the mixed mask retains the old path.
    Runs summarized(const Faces& faces, uint32_t mask, uint32_t first, uint32_t flags) {
        auto total = TerrainRecordTotal(flags);
        auto occupied = TerrainRecordMask(flags);
        if (total && !(occupied & mask))
            return {};
        if (total && (occupied & mask) == occupied)
            return {{first, total}};
        return reference(faces, mask, first);
    }
}
TEST(TerrainRecords, FlagsKeepTheRuns) {
    std::mt19937 random(7231);
    unsigned shortcuts = 0;
    for (unsigned i = 0; i < 4000; ++i) {
        Faces faces{};
        uint32_t total = 0, occupied = 0;
        for (unsigned j = 0; j < faces.size(); ++j) {
            faces[j] = random() % 3 ? (random() % 1000) * 6 : 0;
            if (faces[j])
                occupied |= 1u << j;
            total += faces[j];
        }
        if (i % 31 == 0) {
            faces[0] += 0x1000002;
            total += 0x1000002;
            occupied |= 1u;
        }
        bool lod = i % 2;
        auto flags = TerrainRecordFlags(lod, faces);
        EXPECT_EQ((flags & 1u), uint32_t(lod));
        EXPECT_EQ(TerrainRecordTotal(flags), (total > 0xffffffu ? 0 : total));
        EXPECT_EQ(TerrainRecordMask(flags), (total > 0xffffffu ? 0 : occupied));
        for (uint32_t mask = 0; mask < 128; ++mask) {
            const uint32_t first = i * 6;
            EXPECT_EQ(reference(faces, mask, first), summarized(faces, mask, first, flags));
            if (TerrainRecordTotal(flags) && ((occupied & mask) == occupied || !(occupied & mask)))
                ++shortcuts;
        }
    }
}

TEST(TerrainProbe, RunsOnlyOnChange) {
    TerrainProbeCache probe;
    TerrainProbeKey key{};
    EXPECT_TRUE(probe.NeedsProbe(key));
    for (unsigned i = 0; i < 10000; ++i)
        EXPECT_FALSE(probe.NeedsProbe(key));
    key.camera[0] = 1;
    EXPECT_TRUE(probe.NeedsProbe(key));
    for (unsigned i = 0; i < 31; ++i) {
        key.camera[0] += 1;
        EXPECT_FALSE(probe.NeedsProbe(key));
    }
    EXPECT_TRUE(probe.NeedsProbe(key));
    ++key.radius;
    EXPECT_TRUE(probe.NeedsProbe(key));
    key.faces = true;
    EXPECT_TRUE(probe.NeedsProbe(key));
    key.cave = true;
    EXPECT_TRUE(probe.NeedsProbe(key));
    probe.Reset();
    EXPECT_TRUE(probe.NeedsProbe(key));
}

TEST(TerrainProbe, SectionsAreCountedOncePerEpoch) {
    TerrainSectionCount counts;
    unsigned visits = 0;
    auto count = [&] {
        return ++visits;
    };
    for (uint64_t e = 0; e < 100; ++e)
        for (int j = 0; j < 100; ++j)
            EXPECT_EQ(counts.Get(e, count), e + 1);
    EXPECT_EQ(visits, 100);
}

TEST(TerrainRecords, HalfTerrainLayout) {
    std::mt19937 random(7231);

    constexpr std::array<float, 9> values{0.f,
                                          -0.f,
                                          1.f,
                                          2.5f,
                                          0.000000059604644775390625f,
                                          0.2f,
                                          65504.f,
                                          std::numeric_limits<float>::infinity(),
                                          std::numeric_limits<float>::quiet_NaN()};
    for (unsigned i = 0; i < 50000; ++i) {
        std::array<Vertex, 4> vertices{};
        for (auto& v : vertices) {
            auto val = [&] {
                return values[random() % values.size()];
            };
            v.x = val();
            v.y = val();
            v.z = val();
            v.u = val();
            v.v = val();
        }
        for (bool pos : {false, true}) {
            auto actual = CheckHalfTerrainLayout(vertices, pos);
            bool uv = std::all_of(vertices.begin(), vertices.end(), HalfUv);
            EXPECT_EQ(actual.uv, uv);
            EXPECT_EQ(actual.position,
                      (uv && pos && std::all_of(vertices.begin(), vertices.end(), HalfPosition)));
        }
    }
}

TEST(SkinBudget, FollowsItsCost) {
    SkinCpuBudget budget;
    EXPECT_EQ(budget.limit, 4096);
    budget.Observe(64, 64000);
    budget.Reset();
    EXPECT_EQ(budget.limit, 250);
    EXPECT_EQ(budget.nsPerVertex, 1000);
    EXPECT_TRUE(budget.Take(192, false));
    EXPECT_FALSE(budget.Take(59, false));
    EXPECT_FALSE(budget.Take(1, true));
    budget.Reset();
    EXPECT_TRUE(budget.Take(192, false));
    budget.Observe(192, 10000000);
    budget.Reset();
    EXPECT_EQ(budget.limit, 192);
    for (unsigned i = 0; i < 100; ++i) {
        budget.Observe(192, 1920);
        budget.Reset();
    }
    EXPECT_EQ(budget.limit, 4096);
}

TEST(FilteredOutput, IsFused) {
    for (unsigned bits = 0; bits < 128; ++bits) {
        bool s = bits & 1, t = bits & 2, sh = bits & 4, fmt = bits & 8, builtin = bits & 16,
             effects = bits & 32, disabled = bits & 64;
        EXPECT_EQ(FuseFilteredOutput(s, t, sh, fmt, builtin, effects, disabled),
                  ((s || (t && sh)) && fmt && builtin && !effects && !disabled));
    }
}
