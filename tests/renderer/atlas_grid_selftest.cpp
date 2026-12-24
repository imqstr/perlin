#include "client/systems/gfx/AtlasGrid.hpp"
#include "client/systems/renderer/gpu/transfer/AtlasLayerBatch.hpp"

#include <gtest/gtest.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <random>
#include <set>
#include <tuple>
#include <vector>

using namespace perlin;

namespace {

    int Texel(float coordinate, int size) {
        const float wrapped = coordinate - std::floor(coordinate);
        return std::min(static_cast<int>(wrapped * static_cast<float>(size)), size - 1);
    }
}

TEST(AtlasGrid, FollowsTheLayerLimit) {
    EXPECT_EQ(AtlasGrid(2048), 1) << "a layer per tile where the device has enough";
    EXPECT_EQ(AtlasGrid(4096), 1);
    EXPECT_EQ(AtlasGrid(1024), 2) << "four tiles per layer from 512 layers";
    EXPECT_EQ(AtlasGrid(512), 2);
    EXPECT_EQ(AtlasGrid(256), 4) << "sixteen tiles per layer at the smallest guaranteed limit";
}

TEST(AtlasGrid, TilesDoNotOverlap) {
    for (const int limit : {1, 64, 256, 300, 512, 1000, 1024, 2047, 2048, 16384}) {
        const int grid = AtlasGrid(limit);
        std::set<std::tuple<uint32_t, uint32_t, uint32_t>> used;
        SCOPED_TRACE("every tile of a page fits the device limit");

        for (int tile = 0; tile < kAtlasPageTiles; ++tile) {
            const AtlasCell cell = AtlasCellOf(tile, grid);
            EXPECT_LT(cell.layer, static_cast<uint32_t>(limit));
            EXPECT_LT(cell.x, static_cast<uint32_t>(grid));
            EXPECT_LT(cell.y, static_cast<uint32_t>(grid));
            used.emplace(cell.layer, cell.x, cell.y);
        }

        EXPECT_EQ(used.size(), static_cast<size_t>(kAtlasPageTiles)) << "no two tiles share a cell";
    }
}

TEST(AtlasGrid, PackedTilesRepeatLikeLoneOnes) {
    // The wrap in atlas_pages.slang reads the texel that a repeating sampler reads from a lone tile.
    std::mt19937 rng(91827);
    std::uniform_real_distribution<float> coordinate(-64.0f, 64.0f);
    for (int i = 0; i < 200000; ++i) {
        const int size = 16 << (rng() % 5), grid = 1 << (1 + rng() % 2);
        const int mip = static_cast<int>(rng() % static_cast<uint32_t>(std::log2(size) + 1));
        const float uv =
            i % 4 ? coordinate(rng)
                  : static_cast<float>(static_cast<int>(rng() % 4096) - 2048) / static_cast<float>(size);
        const int corner = static_cast<int>(rng() % static_cast<uint32_t>(grid));
        const float margin = 0.5f / static_cast<float>(size);
        const float inside = std::clamp(uv - std::floor(uv), margin, 1.0f - margin);
        const float packed = (static_cast<float>(corner) + inside) / static_cast<float>(grid);
        const int mipSize = size >> mip;
        const int texel = static_cast<int>(std::floor(packed * static_cast<float>(mipSize * grid)));
        ASSERT_EQ(texel, corner * mipSize + Texel(uv, mipSize))
            << "uv " << uv << " size " << size << " mip " << mip << " grid " << grid;
    }
}

TEST(AtlasGrid, LayersAreWrittenLikeSingleTiles) {
    constexpr int tilePx = 4, mipCount = 3;
    std::mt19937 rng(20261224);
    for (const int grid : {1, 2, 4, 8}) {
        SCOPED_TRACE(grid);
        std::map<std::tuple<int, uint32_t, uint32_t>, std::vector<uint32_t>> expected, actual;
        size_t copies = 0;
        const auto write = [&](auto& texels, int page, uint32_t layer, uint32_t mip, uint32_t x, uint32_t y,
                               uint32_t width, uint32_t height, const uint8_t* rgba, uint32_t rowBytes) {
            const uint32_t side = static_cast<uint32_t>((tilePx >> mip) * grid);
            ASSERT_LE(x + width, side);
            ASSERT_LE(y + height, side);
            auto& target = texels[{page, layer, mip}];
            target.resize(size_t{side} * side, 0xdeadbeefu);
            for (uint32_t row = 0; row < height; ++row)
                std::memcpy(&target[size_t{y + row} * side + x],
                            rgba + size_t{row} * (rowBytes ? rowBytes : width * 4), size_t{width} * 4);
        };
        gpu::AtlasLayerBatch batch(grid, tilePx, [&](auto... copy) {
            ++copies;
            write(actual, copy...);
        });
        const int first = kAtlasPageTiles - 70, last = kAtlasPageTiles + 131;
        for (int tile = first; tile < last; ++tile) {
            gpu::TileMips mips(mipCount);
            const AtlasCell cell = AtlasCellOf(tile % kAtlasPageTiles, grid);
            for (uint32_t mip = 0; mip < mipCount; ++mip) {
                const uint32_t size = tilePx >> mip;
                mips[mip].resize(size_t{size} * size * 4);
                for (uint8_t& value : mips[mip])
                    value = static_cast<uint8_t>(rng());
                write(expected, tile / kAtlasPageTiles, cell.layer, mip, cell.x * size, cell.y * size, size,
                      size, mips[mip].data(), 0);
            }
            batch.Add(tile, mips);
        }
        batch.Flush();
        EXPECT_EQ(actual, expected);
        if (grid == 4)
            EXPECT_EQ(copies, 15u * mipCount) << "a full layer is one copy per mip";
    }
}
