#include "client/systems/renderer/SoftwareRayVolume.hpp"
#include "client/systems/renderer/SoftwareRayQuality.hpp"
#include "client/systems/resources/BundledShaderPack.hpp"
#include <gtest/gtest.h>
#include <cstdio>
#include <cstring>
#include <vector>

using namespace perlin::rayvolume;

TEST(SoftwareRayVolume, IndicesAndEncoding) {
    // Every world-space cell must map to exactly one RGBA8 pixel.
    std::vector<bool> used(kVolumeCells, false);
    for (int y = 0; y < kSide; ++y)
        for (int z = 0; z < kSide; ++z)
            for (int x = 0; x < kSide; ++x) {
                const auto index = Index(x, y, z);
                EXPECT_LT(index, kVolumeCells);
                EXPECT_FALSE(used[index]);
                EXPECT_EQ((index / kTextureSize) * kTextureSize + index % kTextureSize, index);
                used[index] = true;
            }
    for (unsigned tile = 0; tile < 8192; ++tile)
        for (unsigned light = 0; light < 16; ++light) {
            const auto c = Encode(CellKind::Solid, tile, light);
            EXPECT_EQ(unsigned(c[0]) + unsigned(c[1]) * 256u, tile);
            EXPECT_EQ(c[2], light);
            EXPECT_EQ(c[3], 255);
        }
    EXPECT_EQ(Encode(CellKind::Unknown)[3], 127);
    EXPECT_EQ(Encode(CellKind::Empty)[3], 0);
    EXPECT_FALSE(Inside(-1, 0, 0));
    EXPECT_FALSE(Inside(64, 0, 0));
    EXPECT_TRUE(Inside(63, 63, 63));
    EXPECT_TRUE(perlin::IsBundledName("Vibrant Visuals"));
    EXPECT_TRUE(perlin::IsPathTracingName("Path-Tracing (RTX)"));
    EXPECT_FALSE(perlin::IsPathTracingName("RTXPathTracing_2"));
    EXPECT_TRUE(std::strstr(perlin::BundledPathTracingMeta(), "\"softwareRayTracing\": true"));
}

TEST(SoftwareRayVolume, EmptyBricks) {
    std::vector<Cell> grid(kVolumeCells, Encode(CellKind::Empty));
    grid[Index(2, 2, 2)] = Encode(CellKind::Unknown);
    grid[Index(6, 2, 2)] = Encode(CellKind::LowerSlab);
    EXPECT_EQ(MarkEmptyBricks(grid.data(), 0, 0), 254);
    EXPECT_EQ(grid[Index(3, 3, 3)][3], 0);
    EXPECT_EQ(grid[Index(7, 3, 3)][3], 0);
    EXPECT_EQ(grid[Index(8, 0, 0)][3], 16);
    EXPECT_EQ(grid[Index(16, 0, 0)][3], 0);
    // A water/air boundary can be skipped, an unknown cell or slab cannot.
    grid[Index(16, 1, 0)] = Encode(CellKind::Transmissive);
    grid[Index(20, 1, 0)] = Encode(CellKind::Transmissive);
    grid[Index(21, 1, 0)] = Encode(CellKind::Unknown);
    grid[Index(24, 1, 0)] = Encode(CellKind::Transmissive);
    grid[Index(25, 1, 0)] = Encode(CellKind::LowerSlab);
    EXPECT_EQ(MarkEmptyBricks(grid.data(), 16, 0, 0, 16), 62);
    EXPECT_EQ(grid[Index(16, 1, 0)][3], 16);
    EXPECT_EQ(grid[Index(19, 3, 3)][3], 16);
    EXPECT_EQ(grid[Index(20, 1, 0)][3], 32);
    EXPECT_EQ(grid[Index(24, 1, 0)][3], 32);
    static_assert(kLightStart == 458752 && kTextureHeight == 904);
}

TEST(SoftwareRayVolume, LightGrid) {
    LightGrid sources{}, selected{};
    ConsiderLight(sources, 0, 0, 0, Encode(CellKind::Solid, 1, 13));
    ConsiderLight(sources, 1, 0, 1, Encode(CellKind::Solid, 2, 15));
    ConsiderLight(sources, 63, 63, 63, Encode(CellKind::Solid, 3, 12));
    BuildLightGrid(sources, selected.data());
    EXPECT_EQ(selected[LightIndex(1, 1, 1)], (Cell{1, 0, 1, 15}));
    EXPECT_EQ(selected[LightIndex(15, 15, 15)], (Cell{63, 63, 63, 12}));
    EXPECT_EQ(selected[LightIndex(8, 8, 8)][3], 0);
    sources = {};
    BuildLightGrid(sources, selected.data());
    EXPECT_TRUE(std::all_of(selected.begin(), selected.end(), [](const Cell& c) {
        return c == Cell{};
    }));
}

TEST(SoftwareRayVolume, DirtyRows) {
    RowRange region;
    EXPECT_EQ(region.Count(), 0);
    region.Include(Index(0, 16, 0), 16 * kSide * kSide);
    EXPECT_EQ(region.first, 128);
    EXPECT_EQ(region.Count(), 128);
    region.Include(Index(0, 48, 0), 16 * kSide * kSide);
    EXPECT_EQ(region.Count(), 384);
    EXPECT_EQ(region.end, 512);
    RowRange crossing;
    crossing.Include(MaterialIndex(170), kMaterialTexels);
    EXPECT_EQ(crossing.first, 512);
    EXPECT_EQ(crossing.Count(), 2);
}

TEST(SoftwareRayVolume, MovingTheVolume) {
    std::vector<Cell> grid(kVolumeCells, Encode(CellKind::Empty));
    LightGrid sources{};

    for (int y = 0; y < kSide; ++y)
        for (int z = 0; z < kSide; ++z)
            for (int x = 0; x < kSide; ++x)
                grid[Index(x, y, z)] = {uint8_t(x), uint8_t(y), uint8_t(z), 255};
    for (int dx : {-16, 0, 16, 64})
        for (int dy : {-16, 0, 16})
            for (int dz : {-16, 0, 16}) {
                auto moved = grid;
                sources = {};
                ConsiderLight(sources, 24, 27, 25, Encode(CellKind::Solid, 0, 15));
                MoveOverlap(moved.data(), sources, dx, dy, dz);
                for (int y = 0; y < kSide; ++y)
                    for (int z = 0; z < kSide; ++z)
                        for (int x = 0; x < kSide; ++x)
                            if (Inside(x + dx, y + dy, z + dz))
                                EXPECT_EQ(moved[Index(x, y, z)], grid[Index(x + dx, y + dy, z + dz)]);
                LightGrid expected{};
                if (dx != 64)
                    ConsiderLight(expected, 24 - dx, 27 - dy, 25 - dz, Encode(CellKind::Solid, 0, 15));
                EXPECT_EQ(sources, expected);
            }
}

TEST(SoftwareRayVolume, AdaptiveQuality) {
    AdaptiveQuality quality;
    for (int i = 0; i < 44; ++i)
        EXPECT_EQ(quality.Select(3, 5), 0);
    EXPECT_EQ(quality.Select(3, 5), 1);
    for (int i = 0; i < 44; ++i)
        EXPECT_EQ(quality.Select(3, 5), 1);
    EXPECT_EQ(quality.Select(3, 5), 2);
    for (int i = 0; i < 45; ++i)
        quality.Select(3, 25);
    EXPECT_EQ(quality.Select(3, 25), 1);
    EXPECT_EQ(quality.Select(0, 5), 0);
    EXPECT_EQ(quality.Select(3, 0), 0);
    for (int i = 0; i < 45; ++i)
        EXPECT_EQ(quality.Select(3, i == 5 || i == 15 ? 28 : 4), 0);
    for (int i = 0; i < 45; ++i)
        quality.Select(3, 4);
    EXPECT_EQ(quality.Select(3, -1), 1);
    for (int i = 0; i < 5; ++i)
        EXPECT_EQ(quality.Select(3, 25), 1);
    EXPECT_EQ(quality.Select(3, 25), 0);
    for (int i = 0; i < 90; ++i)
        EXPECT_EQ(quality.Select(3, 4), 0);
}
