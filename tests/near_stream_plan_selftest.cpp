// NearStreamPlan never skips a near/far terrain stream the cull shader could write.
#include "client/systems/renderer/gpu/terrain/NearStreamPlan.hpp"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <vector>

namespace {
    struct Rec {
        float minX, minY, minZ, maxX, maxY, maxZ;
        uint32_t bucket;
        uint32_t flags = 0;
        uint32_t faces[7]{6, 6, 6, 6, 6, 6, 6};
    };
    // terrain_cull.slang reserveCommands, evaluated two ways (plain and fused)
    // to model compiler differences on the GPU.
    bool ShaderNear(const Rec& r, const float c[3], bool fused) {
        const float dx = std::max(std::max(r.minX - c[0], c[0] - r.maxX), 0.0f);
        const float dy = std::max(std::max(r.minY - c[1], c[1] - r.maxY), 0.0f);
        const float dz = std::max(std::max(r.minZ - c[2], c[2] - r.maxZ), 0.0f);
        const float d2 = fused ? std::fma(dz, dz, std::fma(dy, dy, dx * dx)) : dx * dx + dy * dy + dz * dz;
        return d2 <= 1600.0f;
    }
}

int main() {
    std::mt19937 rng(11);
    std::uniform_real_distribution<float> pos(-200.0f, 200.0f);
    int failures = 0, skippedNear = 0, skippedFar = 0;
    uint64_t advertised = 0, original = 0;
    for (int trial = 0; trial < 300; trial++) {
        const float cam[3] = {pos(rng) + 12345.6f, pos(rng) * 0.2f + 64.0f, pos(rng) - 7654.3f};
        const uint32_t buckets = 3 * 6;
        std::vector<Rec> recs;
        for (int i = 0; i < 400; i++) {
            Rec r;
            // Sections near the 40-block boundary on purpose, plus far ones.
            const float dist = (i % 3 == 0) ? 40.0f + (pos(rng) / 400.0f) : std::fabs(pos(rng));
            const float ang = pos(rng);
            r.minX = std::floor((cam[0] + dist * std::cos(ang)) / 16.0f) * 16.0f;
            r.minZ = std::floor((cam[2] + dist * std::sin(ang)) / 16.0f) * 16.0f;
            r.minY = std::floor((cam[1] + pos(rng) * 0.1f) / 16.0f) * 16.0f;
            r.maxX = r.minX + 16;
            r.maxY = r.minY + 16;
            r.maxZ = r.minZ + 16;
            r.bucket = static_cast<uint32_t>(rng() % buckets);
            for (auto& n : r.faces)
                n = rng() % 3 ? 6 * (rng() % 20000) : 0;
            r.flags = perlin::gpu::TerrainRecordFlags(false, r.faces);
            recs.push_back(r);
        }
        // Group by bucket: only some buckets get records at all.
        for (auto& r : recs)
            if (r.bucket % 3 == 0 && r.bucket / 3 >= 3)
                r.bucket = (r.bucket / 3 % 3) * 3;
        perlin::gpu::NearStreamPlan plan;
        plan.Build(std::span<const Rec>(recs), cam, buckets, 3, 0);
        for (const Rec& r : recs) {
            if (r.bucket % 3 != 0)
                continue;
            for (bool fused : {false, true}) {
                const bool nearSide = ShaderNear(r, cam, fused);
                if (nearSide && !plan.Near(r.bucket)) {
                    std::fprintf(stderr, "FAIL near stream skipped\n");
                    ++failures;
                }
                if (!nearSide && !plan.Far(r.bucket)) {
                    std::fprintf(stderr, "FAIL far stream skipped\n");
                    ++failures;
                }
            }
        }
        auto span = std::span<const Rec>(recs);
        for (float move : {0.f, 3.99f, 4.25f, -8.f, 60.f}) {
            const float eye[] = {cam[0] + move, cam[1], cam[2]};
            plan.Update(span, eye, true);
            plan.UpdateCommandBounds(span);
            uint32_t full[buckets]{}, close[buckets]{}, distant[buckets]{};
            for (const auto& r : recs) {
                const auto n = perlin::gpu::TerrainRecordCommandBound(r.flags, r.faces);
                full[r.bucket] += n;
                if (ShaderNear(r, eye, true) || ShaderNear(r, eye, false))
                    close[r.bucket] += n;
                if (!ShaderNear(r, eye, true) || !ShaderNear(r, eye, false))
                    distant[r.bucket] += n;
            }
            for (uint32_t b = 0; b < buckets; b += 3) {
                if (!plan.Near(b) || !plan.Far(b))
                    continue;
                const auto a = plan.CommandLimit(b, true, full[b]);
                const auto d = plan.CommandLimit(b, false, full[b]);
                if (a < close[b] || d < distant[b])
                    ++failures;
                original += 2 * full[b];
                advertised += a + d;
            }
        }
        plan.Invalidate();
        if (plan.CommandLimit(0, true, 9876) != 9876)
            ++failures;
        plan.Build(span, cam, buckets, 3, 0);
        for (uint32_t b = 0; b < buckets; b += 3) {
            skippedNear += !plan.Near(b);
            skippedFar += !plan.Far(b);
        }
    }
    std::printf("     skipped %d near and %d far submissions across 300 frames\n", skippedNear, skippedFar);
    std::printf("split command bounds %llu -> %llu\n", static_cast<unsigned long long>(original),
                static_cast<unsigned long long>(advertised));
    if (failures || skippedNear == 0 || advertised >= original)
        return EXIT_FAILURE;
    std::puts("near_stream_plan_selftest: ok");
    return 0;
}
