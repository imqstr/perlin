#include "client/systems/renderer/gpu/terrain/NearStreamPlan.hpp"

#include <gtest/gtest.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <limits>
#include <random>
#include <vector>

namespace {
    struct Record {
        float minX, minY, minZ, maxX, maxY, maxZ;
        uint32_t bucket;
        uint32_t flags = 0;
        uint32_t faces[7]{6};
    };
    using perlin::gpu::NearStreamPlan;

    std::vector<std::pair<int, perlin::gpu::RecordBlock>> Blocks(std::span<const Record> records) {
        std::vector<std::pair<int, perlin::gpu::RecordBlock>> blocks;
        for (uint32_t i = 0; i < records.size(); ++i)
            blocks.push_back({0, perlin::gpu::SummarizeRecords(records.subspan(i, 1), i)});
        return blocks;
    }

    float Distance(const Record& r, const float* camera) {
        const float x = std::max({r.minX - camera[0], camera[0] - r.maxX, 0.0f});
        const float y = std::max({r.minY - camera[1], camera[1] - r.maxY, 0.0f});
        const float z = std::max({r.minZ - camera[2], camera[2] - r.maxZ, 0.0f});
        return x * x + y * y + z * z;
    }
    bool ShaderVisible(const Record& r, const float planes[6][4], bool fused) {
        for (unsigned i = 0; i < 6; ++i) {
            const auto& p = planes[i];
            const float x = p[0] >= 0 ? r.maxX : r.minX;
            const float y = p[1] >= 0 ? r.maxY : r.minY;
            const float z = p[2] >= 0 ? r.maxZ : r.minZ;
            const float d = fused ? std::fma(p[0], x, std::fma(p[1], y, std::fma(p[2], z, p[3])))
                                  : p[0] * x + p[1] * y + p[2] * z + p[3];
            if (d < 0)
                return false;
        }
        return true;
    }

    void OldPlan(std::span<const Record> records, const float* cam, unsigned buckets, std::vector<uint8_t>& n,
                 std::vector<uint8_t>& f) {
        n.assign(buckets, 0);
        f.assign(buckets, 0);
        for (const auto& r : records) {
            if (r.bucket >= buckets || r.bucket % 3 || (n[r.bucket] && f[r.bucket]))
                continue;
            const auto d = Distance(r, cam);
            n[r.bucket] |= d <= NearStreamPlan::kNearLimit;
            f[r.bucket] |= d >= NearStreamPlan::kFarLimit;
        }
    }
}

TEST(TerrainBucketBounds, MatchTheReference) {
    constexpr unsigned buckets = 90;
    std::mt19937 rng(293812);
    std::uniform_real_distribution<float> pos(-500, 500), delta(-24, 24), normal(-1, 1);
    std::vector<Record> records;
    std::vector<uint8_t> n, f;
    NearStreamPlan plan;
    size_t checked = 0, skipped = 0;
    for (unsigned scene = 0; scene < 120; ++scene) {
        const float origin = scene % 3 == 0 ? 29000000.f : scene % 3 == 1 ? -29000000.f : 0.f;
        records.clear();
        for (unsigned b = 0; b < buckets; ++b) {
            const float x = origin + pos(rng), y = pos(rng), z = origin + pos(rng);
            for (unsigned j = 0; j < 40; ++j) {
                const float lx = x + delta(rng), ly = y + delta(rng), lz = z + delta(rng);
                records.push_back({lx, ly, lz, lx + 16, ly + 16, lz + 16, b});
            }
        }
        std::shuffle(records.begin(), records.end(), rng);
        records.push_back({0, 0, 0, 0, 0, 0, UINT32_MAX});
        const auto span = std::span<const Record>(records);
        plan.Rebuild(Blocks(span), span.size(), buckets, 3, 0);
        ASSERT_TRUE(plan.Matches(span.size(), buckets, 3, 0));
        for (unsigned frame = 0; frame < 12; ++frame) {
            const float camera[3] = {origin + pos(rng), pos(rng), origin + pos(rng)};
            // Verify exact agreement with the previous conservative near/far plan.
            plan.Update(span, camera, true);
            OldPlan(span, camera, buckets, n, f);
            for (unsigned b = 0; b < buckets; b += 3) {
                ASSERT_EQ(plan.Near(b), bool(n[b]));
                ASSERT_EQ(plan.Far(b), bool(f[b]));
            }
            float planes[6][4];
            for (auto& p : planes) {
                p[0] = normal(rng);
                p[1] = normal(rng);
                p[2] = normal(rng);
                p[3] = -(p[0] * camera[0] + p[1] * camera[1] + p[2] * camera[2]) + pos(rng);
            }
            plan.Update(span, camera, true, planes);
            // Repeated identical frames must retain the same answer.
            plan.Update(span, camera, true, planes);
            for (const auto& r : records) {
                if (r.bucket >= buckets)
                    continue;
                const bool possible = ShaderVisible(r, planes, false) || ShaderVisible(r, planes, true);
                ASSERT_FALSE((!plan.MayDraw(r.bucket) || !plan.MayDrawInPlanes(r.bucket, planes)) &&
                             possible);
                if (!plan.MayDraw(r.bucket))
                    ++skipped;
                if (possible && r.bucket % 3 == 0) {
                    const float d = Distance(r, camera);
                    ASSERT_FALSE(d <= NearStreamPlan::kNearLimit && !plan.Near(r.bucket));
                    ASSERT_FALSE(d >= NearStreamPlan::kFarLimit && !plan.Far(r.bucket));
                }
                ++checked;
            }
        }
        plan.Invalidate();
        ASSERT_FALSE(plan.Matches(span.size(), buckets, 3, 0));
    }
    EXPECT_TRUE(skipped);
}

TEST(TerrainBucketBounds, SkipOnlyWhatTheShaderSkips) {
    NearStreamPlan plan;
    // Streaming can replace a bucket without changing record count or camera.
    const float camera[3]{};
    std::vector<Record> one{{0, 0, 0, 16, 16, 16, 0}};
    const auto build = [&] {
        plan.Rebuild(Blocks(one), one.size(), 3, 3, 0);
        plan.Update(std::span<const Record>(one), camera, true);
    };
    build();
    EXPECT_TRUE(plan.Near(0));
    EXPECT_FALSE(plan.Far(0));
    one[0] = {200, 0, 0, 216, 16, 16, 0};
    plan.Invalidate();
    build();
    EXPECT_FALSE(plan.Near(0));
    EXPECT_TRUE(plan.Far(0));
    plan.BuildUncached(std::span<const Record>(one), Blocks(one), camera, 3, 3, 0, true);
    EXPECT_FALSE(plan.Near(0));
    EXPECT_TRUE(plan.Far(0));
    EXPECT_TRUE(plan.MayDraw(0));
    EXPECT_FALSE(plan.Matches(one.size(), 3, 3, 0));
    one[0].minX = std::numeric_limits<float>::quiet_NaN();
    build();
    EXPECT_TRUE(plan.Near(0));
    EXPECT_TRUE(plan.Far(0));
    EXPECT_TRUE(plan.MayDraw(0));
}

TEST(TerrainBucketBounds, BlocksMatchSingleRecords) {
    constexpr unsigned buckets = 12;
    std::mt19937 rng(77);
    for (unsigned scene = 0; scene < 60; ++scene) {
        std::vector<Record> records;
        std::vector<std::pair<int, perlin::gpu::RecordBlock>> chunks;
        for (int chunk = 0; chunk < 80; ++chunk) {
            const auto start = static_cast<uint32_t>(records.size());
            const float x = float(int(rng() % 21) - 10) * 16, z = float(int(rng() % 21) - 10) * 16;
            const uint32_t page = rng() % (buckets / 3);
            for (uint32_t layer = 0; layer < 3; ++layer)
                for (uint32_t n = rng() % 6; n-- > 0;) {
                    const float y = float(int(rng() % 16) - 4) * 16;
                    Record r{x, y, z, x + 16, y + 16, z + 16, page * 3 + layer};
                    for (auto& face : r.faces)
                        face = rng() % 2 ? 6 * (rng() % 30000) : 0;
                    r.flags = perlin::gpu::TerrainRecordFlags(false, r.faces);
                    records.push_back(r);
                }
            const auto block = std::span<const Record>(records).subspan(start);
            chunks.push_back({chunk, perlin::gpu::SummarizeRecords(block, start)});
        }
        const auto span = std::span<const Record>(records);
        NearStreamPlan single, grouped;
        single.Rebuild(Blocks(span), span.size(), buckets, 3, 0);
        grouped.Rebuild(chunks, span.size(), buckets, 3, 0);
        for (unsigned frame = 0; frame < 20; ++frame) {
            const float camera[3] = {float(rng() % 320) - 160, float(rng() % 200) - 40,
                                     float(rng() % 320) - 160};
            single.Update(span, camera, true);
            grouped.Update(span, camera, true);
            single.UpdateCommandBounds(span);
            grouped.UpdateCommandBounds(span);
            NearStreamPlan streaming;
            streaming.BuildUncached(span, chunks, camera, buckets, 3, 0, true);
            std::vector<uint8_t> n, f;
            OldPlan(span, camera, buckets, n, f);
            for (unsigned b = 0; b < buckets; b += 3) {
                ASSERT_EQ(grouped.Near(b), bool(n[b]));
                ASSERT_EQ(grouped.Far(b), bool(f[b]));
                ASSERT_EQ(streaming.Near(b), bool(n[b]));
                ASSERT_EQ(streaming.Far(b), bool(f[b]));
                for (const bool close : {true, false})
                    ASSERT_EQ(grouped.CommandLimit(b, close, UINT32_MAX),
                              single.CommandLimit(b, close, UINT32_MAX));
            }
        }
    }
}
