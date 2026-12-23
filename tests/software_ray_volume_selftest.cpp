#include "client/systems/renderer/SoftwareRayVolume.hpp"
#include "client/systems/renderer/SoftwareRayQuality.hpp"
#include "client/systems/resources/BundledShaderPack.hpp"
#include <cstdio>
#include <cstring>
#include <vector>

using namespace perlin::rayvolume;
#define CHECK(x)                                                                                             \
    do {                                                                                                     \
        if (!(x)) {                                                                                          \
            std::fprintf(stderr, "line %d: %s\n", __LINE__, #x);                                             \
            return 1;                                                                                        \
        }                                                                                                    \
    } while (false)
int main(int argc, char**) {
    // Every world-space cell must map to exactly one RGBA8 pixel.
    std::vector<bool> used(kVolumeCells, false);
    for (int y = 0; y < kSide; ++y)
        for (int z = 0; z < kSide; ++z)
            for (int x = 0; x < kSide; ++x) {
                const auto index = Index(x, y, z);
                CHECK(index < kVolumeCells && !used[index]);
                CHECK((index / kTextureSize) * kTextureSize + index % kTextureSize == index);
                used[index] = true;
            }
    for (unsigned tile = 0; tile < 8192; ++tile)
        for (unsigned light = 0; light < 16; ++light) {
            const auto c = Encode(CellKind::Solid, tile, light);
            CHECK(unsigned(c[0]) + unsigned(c[1]) * 256u == tile && c[2] == light && c[3] == 255);
        }
    CHECK(Encode(CellKind::Unknown)[3] == 127 && Encode(CellKind::Empty)[3] == 0);
    CHECK(!Inside(-1, 0, 0) && !Inside(64, 0, 0) && Inside(63, 63, 63));
    CHECK(perlin::IsBundledName("Vibrant Visuals") && perlin::IsPathTracingName("Path-Tracing (RTX)"));
    CHECK(!perlin::IsPathTracingName("RTXPathTracing_2"));
    CHECK(std::strstr(perlin::BundledPathTracingMeta(), "\"softwareRayTracing\": true"));
    std::vector<Cell> grid(kVolumeCells, Encode(CellKind::Empty));
    grid[Index(2, 2, 2)] = Encode(CellKind::Unknown);
    grid[Index(6, 2, 2)] = Encode(CellKind::LowerSlab);
    CHECK(MarkEmptyBricks(grid.data(), 0, 0) == 254);
    CHECK(grid[Index(3, 3, 3)][3] == 0 && grid[Index(7, 3, 3)][3] == 0);
    CHECK(grid[Index(8, 0, 0)][3] == 16 && grid[Index(16, 0, 0)][3] == 0);
    // A water/air boundary can be skipped, an unknown cell or slab cannot.
    grid[Index(16, 1, 0)] = Encode(CellKind::Transmissive);
    grid[Index(20, 1, 0)] = Encode(CellKind::Transmissive);
    grid[Index(21, 1, 0)] = Encode(CellKind::Unknown);
    grid[Index(24, 1, 0)] = Encode(CellKind::Transmissive);
    grid[Index(25, 1, 0)] = Encode(CellKind::LowerSlab);
    CHECK(MarkEmptyBricks(grid.data(), 16, 0, 0, 16) == 62);
    CHECK(grid[Index(16, 1, 0)][3] == 16 && grid[Index(19, 3, 3)][3] == 16);
    CHECK(grid[Index(20, 1, 0)][3] == 32 && grid[Index(24, 1, 0)][3] == 32);
    static_assert(kLightStart == 458752 && kTextureHeight == 904);
    LightGrid sources{}, selected{};
    ConsiderLight(sources, 0, 0, 0, Encode(CellKind::Solid, 1, 13));
    ConsiderLight(sources, 1, 0, 1, Encode(CellKind::Solid, 2, 15));
    ConsiderLight(sources, 63, 63, 63, Encode(CellKind::Solid, 3, 12));
    BuildLightGrid(sources, selected.data());
    CHECK((selected[LightIndex(1, 1, 1)] == Cell{1, 0, 1, 15}));
    CHECK((selected[LightIndex(15, 15, 15)] == Cell{63, 63, 63, 12}));
    CHECK(selected[LightIndex(8, 8, 8)][3] == 0);
    sources = {};
    BuildLightGrid(sources, selected.data());
    CHECK(std::all_of(selected.begin(), selected.end(), [](const Cell& c) {
        return c == Cell{};
    }));
    RowRange region;
    CHECK(region.Count() == 0);
    region.Include(Index(0, 16, 0), 16 * kSide * kSide);
    CHECK(region.first == 128 && region.Count() == 128);
    region.Include(Index(0, 48, 0), 16 * kSide * kSide);
    CHECK(region.Count() == 384 && region.end == 512);
    RowRange crossing;
    crossing.Include(MaterialIndex(170), kMaterialTexels);
    CHECK(crossing.first == 512 && crossing.Count() == 2);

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
                                CHECK(moved[Index(x, y, z)] == grid[Index(x + dx, y + dy, z + dz)]);
                LightGrid expected{};
                if (dx != 64)
                    ConsiderLight(expected, 24 - dx, 27 - dy, 25 - dz, Encode(CellKind::Solid, 0, 15));
                CHECK(sources == expected);
            }

    AdaptiveQuality quality;
    for (int i = 0; i < 44; ++i)
        CHECK(quality.Select(3, 5) == 0);
    CHECK(quality.Select(3, 5) == 1);
    for (int i = 0; i < 44; ++i)
        CHECK(quality.Select(3, 5) == 1);
    CHECK(quality.Select(3, 5) == 2);
    for (int i = 0; i < 45; ++i)
        quality.Select(3, 25);
    CHECK(quality.Select(3, 25) == 1);
    CHECK(quality.Select(0, 5) == 0 && quality.Select(3, 0) == 0);
    for (int i = 0; i < 45; ++i)
        CHECK(quality.Select(3, i == 5 || i == 15 ? 28 : 4) == 0);
    for (int i = 0; i < 45; ++i)
        quality.Select(3, 4);
    CHECK(quality.Select(3, -1) == 1);
    for (int i = 0; i < 5; ++i)
        CHECK(quality.Select(3, 25) == 1);
    CHECK(quality.Select(3, 25) == 0);
    for (int i = 0; i < 90; ++i)
        CHECK(quality.Select(3, 4) == 0);
    if (argc > 1)
        std::puts(perlin::BundledPathTracingMeta());
    else
        std::puts("software ray volume selftest passed");
}
