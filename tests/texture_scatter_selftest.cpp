// Animated atlas tiles are written by a compute scatter instead of one copy per
// mip and layer. The packed job buffer, applied as the shader applies it, must
// give exactly the image that ordinary texture copies give.
#include "client/systems/renderer/gpu/transfer/TextureScatter.hpp"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <random>
#include <vector>

using namespace perlin::gpu;

static int checks = 0, failures = 0;
#define CHECK(condition)                                                                                     \
    do {                                                                                                     \
        ++checks;                                                                                            \
        if (!(condition)) {                                                                                  \
            std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #condition);                                \
            ++failures;                                                                                      \
        }                                                                                                    \
    } while (0)

int main() {
    // The shader stores float(byte) / 255 to an RGBA8 UNORM texel. Graphics APIs
    // convert with round-to-nearest, which must give the byte back exactly.
    bool exact = true;
    for (uint32_t v = 0; v < 256; ++v) {
        const float stored = static_cast<float>(v) / 255.0f;
        exact = exact && static_cast<uint32_t>(std::nearbyint(stored * 255.0f)) == v &&
                std::fabs(stored * 255.0f - static_cast<float>(v)) < 0.01f;
    }
    CHECK(exact);

    std::mt19937 rng(77);
    ScatterCoverage coverage;
    {
        ScatterWrite w{1, 0, 0, 15, 15, 2, 2, 0};
        CHECK(!coverage.MayOverlap(w, true));
        w.x = w.y = 16;
        CHECK(coverage.MayOverlap(w, false));
        w.width = 512;
        CHECK(coverage.MayOverlap(w, false));
        w.width = 1;
        w.x = 500;
        CHECK(coverage.MayOverlap(w, false));
        CHECK(!coverage.MayOverlap(w, true));
    }
    for (int round = 0; round < 200; ++round) {
        const uint32_t textures = 1 + rng() % 3, layers = 1 + rng() % 40, tile = 1u << (rng() % 6);
        const uint32_t mips = 1 + static_cast<uint32_t>(std::log2(tile));
        // images[texture][mip] holds layers * size * size texels.
        std::vector<std::vector<std::vector<uint32_t>>> viaCopy(textures), viaScatter;
        for (auto& t : viaCopy) {
            t.resize(mips);
            for (uint32_t m = 0; m < mips; ++m) {
                const uint32_t s = std::max(1u, tile >> m);
                t[m].resize(size_t{layers} * s * s);
                for (auto& texel : t[m])
                    texel = rng();
            }
        }
        viaScatter = viaCopy;

        std::vector<ScatterWrite> writes;
        std::vector<uint32_t> texels;
        const uint32_t count = rng() % 300;
        for (uint32_t i = 0; i < count; ++i) {
            ScatterWrite w;
            w.texture = rng() % textures;
            w.mip = rng() % mips;
            w.layer = rng() % layers;
            const uint32_t s = std::max(1u, tile >> w.mip);
            w.width = 1 + rng() % s;
            w.height = 1 + rng() % s;
            w.x = rng() % (s - w.width + 1);
            w.y = rng() % (s - w.height + 1);
            bool overlaps = false;
            for (const ScatterWrite& other : writes)
                overlaps = overlaps || ScatterWritesOverlap(w, other);
            CHECK(coverage.MayOverlap(w, writes.empty()) || !overlaps);
            if (overlaps)
                continue; // the renderer turns overlapping writes into ordinary copies
            w.texel = texels.size();
            for (uint32_t k = 0; k < w.width * w.height; ++k)
                texels.push_back(rng());
            writes.push_back(w);
            auto& image = viaCopy[w.texture][w.mip];
            for (uint32_t y = 0; y < w.height; ++y)
                for (uint32_t x = 0; x < w.width; ++x)
                    image[(size_t{w.layer} * s + w.y + y) * s + w.x + x] =
                        texels[w.texel + size_t{y} * w.width + x];
        }

        std::vector<uint32_t> order;
        std::vector<ScatterBatch> batches;
        const uint32_t maxJobs = round % 2 ? 7 : kScatterMaxJobs;
        PlanScatterBatches(writes, order, batches, maxJobs);
        uint32_t covered = 0;
        bool grouped = true;
        for (const ScatterBatch& b : batches) {
            grouped = grouped && b.count >= 1 && b.count <= maxJobs && b.first == covered;
            uint64_t words = uint64_t{b.count} * kScatterJobWords;
            for (uint32_t j = 0; j < b.count; ++j) {
                const ScatterWrite& w = writes[order[b.first + j]];
                grouped = grouped && w.texture == b.texture && w.mip == b.mip && w.width <= b.maxWidth &&
                          w.height <= b.maxHeight;
                words += uint64_t{w.width} * w.height;
            }
            grouped = grouped && words == b.words;
            covered += b.count;
            std::vector<uint32_t> packed(b.words);
            PackScatterBatch(b, order, writes, texels, packed.data());
            const uint32_t s = std::max(1u, tile >> b.mip);
            ApplyScatterBatch(packed, b.count, s, s, viaScatter[b.texture][b.mip]);
        }
        CHECK(grouped);
        CHECK(covered == writes.size());
        CHECK(viaScatter == viaCopy);
    }

    ScatterWrite a{1, 0, 2, 0, 0, 4, 4, 0}, b = a;
    b.x = 4;
    CHECK(!ScatterWritesOverlap(a, b));
    b.x = 3;
    CHECK(ScatterWritesOverlap(a, b));
    b.layer = 3;
    CHECK(!ScatterWritesOverlap(a, b));

    std::printf("texture_scatter_selftest: %d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
