#include "client/systems/renderer/gpu/terrain/TerrainFaceSplit.hpp"
#include "client/systems/renderer/gpu/terrain/TerrainGather.hpp"
#include <gtest/gtest.h>
#include <chrono>
#include <limits>
#include <random>

using namespace perlin;
using namespace perlin::gpu;
namespace {
    using Clock = std::chrono::steady_clock;
    constexpr size_t kBytes = offsetof(Vertex, normal);

    // Volatile call targets keep both benchmark implementations out of the timing
    // loop's optimizer and ensure each invocation really writes the output.
    void Previous(uint8_t* dst, std::span<const Vertex> v, std::span<const uint32_t> ix) {
        GatherTerrainBytes(dst, reinterpret_cast<const uint8_t*>(v.data()), static_cast<uint32_t>(v.size()),
                           ix, sizeof(Vertex), kBytes);
    }
    void Current(uint8_t* dst, std::span<const Vertex> v, std::span<const uint32_t> ix) {
        GatherTerrainVertices(dst, v, ix, kBytes, false);
    }

    void CheckGather(std::span<const Vertex> v, std::span<const uint32_t> ix) {
        std::vector<uint8_t> a(ix.size() / 6 * 4 * kBytes + 32, 0x5a), b(a);
        Previous(a.data(), v, ix);
        Current(b.data(), v, ix);
        EXPECT_EQ(a, b);
        EXPECT_TRUE(std::all_of(b.end() - 32, b.end(), [](uint8_t x) {
            return x == 0x5a;
        }));
    }

    struct TestSection : MeshSection {
        uint8_t validFaceSplits = 0xffu;
    };
}

TEST(TerrainUploadFastpath, SectionsMatchTheReference) {
    std::mt19937 rng(19313);
    std::vector<Vertex> v(65536);
    // Populate the complete payload with arbitrary bytes: the gather is a byte copy.
    auto* bytes = reinterpret_cast<unsigned char*>(v.data());
    for (size_t i = 0; i < v.size() * sizeof(Vertex); ++i)
        bytes[i] = static_cast<unsigned char>(rng());
    for (int i = 0; i < 100000; ++i) {
        uint32_t base = rng() % 64;
        std::array<uint32_t, 12> ix{base,     base + 1, base + 2, base,     base + 2, base + 3,
                                    base + 5, base + 6, base + 7, base + 5, base + 7, base + 4};
        if (i % 3 == 0)
            ix[rng() % ix.size()] = std::numeric_limits<uint32_t>::max();
        if (i % 7 == 0)
            ix[0] = 0;
        CheckGather(std::span(v).first(rng() % 80), std::span(ix).first(rng() % 13));
        TestSection sec{};
        sec.split = i % 5 != 0;
        for (RenderLayer layer : {RenderLayer::Solid, RenderLayer::CutoutCull}) {
            auto& faces = sec.faces[SplitSlot(layer)];
            uint64_t sum = 0;
            for (auto& n : faces) {
                n = rng() % 100;
                if (i % 11 == 0)
                    n = std::numeric_limits<uint32_t>::max() - n;
                sum += n;
            }
            sec.count[static_cast<size_t>(layer)] = static_cast<uint32_t>(sum) + (i % 3 == 0 ? 1u : 0u);
        }
        const uint8_t prepared = PreparedFaceSplits(sec);
        for (int slot = 0; slot < kRenderLayerCount; ++slot) {
            const auto layer = static_cast<RenderLayer>(slot);
            const int split = SplitSlot(layer);
            uint64_t sum = 0;
            if (split >= 0)
                for (auto n : sec.faces[split])
                    sum += n;
            bool expected = sec.split && split >= 0 && sum == sec.count[slot];
            sec.validFaceSplits = 0xffu;
            EXPECT_EQ(HasCompleteFaceSplit(sec, layer), expected);
            sec.validFaceSplits = prepared;
            EXPECT_EQ(HasCompleteFaceSplit(sec, layer), expected);
        }
    }

    std::vector<uint32_t> ix;
    for (uint32_t j = 0; j < v.size(); j += 4) {
        uint32_t base = (rng() % (v.size() / 4)) * 4;
        if (rng() % 5 == 0)
            ix.insert(ix.end(), {base + 1, base + 2, base + 3, base + 1, base + 3, base});
        else
            ix.insert(ix.end(), {base, base + 1, base + 2, base, base + 2, base + 3});
    }
    CheckGather(v, ix);
}
