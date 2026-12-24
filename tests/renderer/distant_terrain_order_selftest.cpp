#include "client/systems/renderer/gpu/terrain/DistantTerrainOrder.hpp"

#include <gtest/gtest.h>
#include <algorithm>
#include <array>
#include <cstdio>
#include <chrono>
#include <string_view>
#include <random>
#include <vector>

namespace {
    constexpr size_t layers = 5;
    struct Chunk {
        int page;
        std::array<uint32_t, layers> iOff{}, layerCount{};
        std::array<std::vector<std::pair<uint32_t, uint32_t>>, layers> spans;
    };
    struct Visible {
        const Chunk* chunk;
    };
    struct TerrainRun {
        int page;
        uint32_t first, count;
        bool operator==(const TerrainRun&) const = default;
    };
    void Push(std::vector<TerrainRun>& runs, TerrainRun r) {
        if (!runs.empty() && runs.back().page == r.page && runs.back().first + runs.back().count == r.first)
            runs.back().count += r.count;
        else
            runs.push_back(r);
    }
    void Emit(std::vector<TerrainRun>& runs, const Chunk& g, size_t layer) {
        for (auto [first, count] : g.spans[layer])
            Push(runs, {g.page, first, count});
    }
    std::vector<TerrainRun> Reference(std::span<const Visible> nearChunks, std::span<const Visible> distant,
                                      size_t layer) {
        std::vector<TerrainRun> runs;
        for (auto v : nearChunks)
            Emit(runs, *v.chunk, layer);
        const size_t prefix = runs.size();
        for (auto v : distant)
            Emit(runs, *v.chunk, layer);
        std::sort(runs.begin() + static_cast<std::ptrdiff_t>(prefix), runs.end(),
                  [](TerrainRun a, TerrainRun b) {
                      return a.page != b.page ? a.page < b.page : a.first < b.first;
                  });
        size_t w = prefix;
        for (size_t i = prefix; i < runs.size(); ++i) {
            if (w > prefix && runs[w - 1].page == runs[i].page &&
                runs[w - 1].first + runs[w - 1].count == runs[i].first)
                runs[w - 1].count += runs[i].count;
            else
                runs[w++] = runs[i];
        }
        runs.resize(w);
        return runs;
    }
}
TEST(DistantTerrainOrder, MatchesTheReference) {
    std::mt19937 rng(93271);
    perlin::gpu::DistantTerrainOrder order;
    size_t streamed = 0, fallback = 0;
    for (unsigned trial = 0; trial < 10000; ++trial) {
        std::vector<Chunk> chunks(2 + rng() % 64);
        std::array<uint32_t, 4> offsets{};
        for (auto& g : chunks) {
            g.page = static_cast<int>(rng() % offsets.size());
            auto& offset = offsets[g.page];
            for (size_t layer = 0; layer < layers; ++layer) {
                g.iOff[layer] = offset;
                const unsigned sections = 1 + rng() % 8;
                for (unsigned section = 0; section < sections; ++section) {
                    const uint32_t count = 6 * (1 + rng() % 64);
                    if (rng() % 4 != 0)
                        g.spans[layer].emplace_back(offset, count);
                    offset += count;
                }
                g.layerCount[layer] = offset - g.iOff[layer];
            }
            offset += 6 * (rng() % 2);
        }
        std::vector<Visible> visible;
        for (auto& g : chunks)
            visible.push_back({&g});
        std::shuffle(visible.begin(), visible.end(), rng);
        const size_t prefix = rng() % visible.size();
        const auto nearChunks = std::span<const Visible>(visible).first(prefix);
        const auto distant = std::span<const Visible>(visible).subspan(prefix);
        order.Invalidate();
        order.Build(distant);
        for (size_t layer = 0; layer < layers; ++layer) {
            std::vector<TerrainRun> actual;
            for (auto v : nearChunks)
                Emit(actual, *v.chunk, layer);
            const int page = actual.empty() ? -1 : actual.back().page;
            const uint64_t tail = actual.empty() ? 0 : uint64_t{actual.back().first} + actual.back().count;
            const auto expected = Reference(nearChunks, distant, layer);
            if (order.CanStream(distant, page, tail)) {
                ++streamed;
                for (auto i : order.Indices())
                    Emit(actual, *distant[i].chunk, layer);
                ASSERT_EQ(actual, expected)
                    << "distant terrain order mismatch: trial " << trial << " layer " << layer;
            } else {
                ++fallback;
            }
        }
    }
    EXPECT_TRUE(streamed);
    EXPECT_TRUE(fallback);
}

TEST(DistantTerrainOrder, MergedTailsCannotStream) {
    perlin::gpu::DistantTerrainOrder order;
    // The near tail may join the first distant run before the legacy sort.
    Chunk a{}, b{};
    a.page = b.page = 0;
    a.iOff.fill(0);
    a.layerCount.back() = 60;
    b.iOff.fill(60);
    b.layerCount.back() = 60;
    const Visible visible[] = {{&b}, {&a}};
    order.Invalidate();
    order.Build(std::span<const Visible>(visible));
    EXPECT_FALSE(order.CanStream(std::span<const Visible>(visible), 0, 60));
    EXPECT_TRUE(order.CanStream(std::span<const Visible>(visible), 1, 60));
    b.iOff.fill(30);
    order.Invalidate();
    order.Build(std::span<const Visible>(visible));
    EXPECT_FALSE(order.CanStream(std::span<const Visible>(visible), -1, 0));
}
