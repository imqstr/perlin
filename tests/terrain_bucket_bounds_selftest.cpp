#include "client/systems/renderer/gpu/terrain/NearStreamPlan.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <limits>
#include <random>
#include <vector>

namespace {
    struct Record {
        float minX, minY, minZ, maxX, maxY, maxZ;
        uint32_t bucket;
    };
    using perlin::gpu::NearStreamPlan;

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

int main() {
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
        plan.Rebuild(span, buckets, 3, 0);
        if (!plan.Matches(span.size(), buckets, 3, 0))
            return 1;
        for (unsigned frame = 0; frame < 12; ++frame) {
            const float camera[3] = {origin + pos(rng), pos(rng), origin + pos(rng)};
            // Verify exact agreement with the previous conservative near/far plan.
            plan.Update(span, camera, true);
            OldPlan(span, camera, buckets, n, f);
            for (unsigned b = 0; b < buckets; b += 3)
                if (plan.Near(b) != bool(n[b]) || plan.Far(b) != bool(f[b]))
                    return 2;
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
                if ((!plan.MayDraw(r.bucket) || !plan.MayDrawInPlanes(r.bucket, planes)) && possible)
                    return 3;
                if (!plan.MayDraw(r.bucket))
                    ++skipped;
                if (possible && r.bucket % 3 == 0) {
                    const float d = Distance(r, camera);
                    if ((d <= NearStreamPlan::kNearLimit && !plan.Near(r.bucket)) ||
                        (d >= NearStreamPlan::kFarLimit && !plan.Far(r.bucket)))
                        return 4;
                }
                ++checked;
            }
        }
        plan.Invalidate();
        if (plan.Matches(span.size(), buckets, 3, 0))
            return 5;
    }
    // Streaming can replace a bucket without changing record count or camera.
    const float camera[3]{};
    std::vector<Record> one{{0, 0, 0, 16, 16, 16, 0}};
    plan.Build(std::span<const Record>(one), camera, 3, 3, 0);
    if (!plan.Near(0) || plan.Far(0))
        return 6;
    one[0] = {200, 0, 0, 216, 16, 16, 0};
    plan.Invalidate();
    plan.Rebuild(std::span<const Record>(one), 3, 3, 0);
    plan.Update(std::span<const Record>(one), camera, true);
    if (plan.Near(0) || !plan.Far(0))
        return 7;
    plan.BuildUncached(std::span<const Record>(one), camera, 3, 3, 0, true);
    if (plan.Near(0) || !plan.Far(0) || !plan.MayDraw(0) || plan.Matches(one.size(), 3, 3, 0))
        return 10;
    one[0].minX = std::numeric_limits<float>::quiet_NaN();
    plan.Build(std::span<const Record>(one), camera, 3, 3, 0);
    if (!plan.Near(0) || !plan.Far(0) || !plan.MayDraw(0))
        return 8;
    std::printf("%zu record/frame checks; %zu safely excluded from whole-bucket submissions\n", checked,
                skipped);
    return skipped ? 0 : 9;
}
