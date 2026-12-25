// The Overworld's ores, trees and plants, each placed in small terrain made for it.
#include "test_util.hpp"
#include "world/level/block/BlockCatalog.hpp"
#include "world/level/block/Waterlog.hpp"
#include "world/level/levelgen/Generator.hpp"
#include "world/level/levelgen/feature/OverworldFeatures.hpp"

#include <algorithm>
#include <array>
#include <filesystem>
#include <optional>
#include <string>

using namespace perlin::server;
using perlin::kMinY;
using perlin::kSections;
using perlin::kCells;
using namespace perlin::server::bedrock;

namespace {
    BlockId Block(std::string_view name) {
        return Blocks::Get().Id(name);
    }

    // Flat stone up to y 63 in every chunk, and the chunk that features write to.
    class Ground {
    public:
        Ground() {
            for (size_t i = 0; i < raw.size(); ++i) {
                region[i] = &raw[i];
                for (int section = 0; section < 8; ++section) {
                    raw[i].FillSection(section, Block("stone"));
                }
            }
        }
        ChunkColumn& Center() {
            return raw[static_cast<size_t>(DecorationSlot(0, 0))];
        }
        void Fill(int x0, int x1, int y0, int y1, int z0, int z1, BlockId block) {
            for (int x = x0; x <= x1; ++x) {
                for (int y = y0; y <= y1; ++y) {
                    for (int z = z0; z <= z1; ++z) {
                        Center().Set(x, y, z, block);
                    }
                }
            }
        }
        template <class Feature> void Place(const Feature& feature, const IVec3& p, uint32_t seed = 7) {
            out = Center().Clone();
            RawSurface surface({0, 0}, region.data());
            RegionView view({0, 0}, {0, 0}, region.data(), surface);
            MersenneTwister random(seed);
            feature.Place(view, p, random);
            view.TakeBlocks().PlaceIn(*out, 0, 0);
        }
        int Count(std::string_view name) const {
            int count = 0;
            for (int x = 0; x < 16; ++x) {
                for (int z = 0; z < 16; ++z) {
                    for (int y = kMinY; y < 128; ++y) {
                        count += Is(x, y, z, name);
                    }
                }
            }
            return count;
        }
        bool Is(int x, int y, int z, std::string_view name) const {
            return Blocks::Get().SameKind(out->Get(x, y, z), Block(name));
        }

        std::array<ChunkColumn, kDecorationArea> raw;
        std::array<const ChunkColumn*, kDecorationArea> region{};
        std::optional<ChunkColumn> out;
    };

    void TestExposureDraws() {
        MersenneTwister actual(12345), expected(12345);
        CHECK(!OreRequiresExposureCheck(actual, 0.0) && OreRequiresExposureCheck(actual, 1.0));
        for (int i = 0; i < 128; ++i) {
            const double chance = i % 2 ? 0.25 : 0.5;
            CHECK(OreRequiresExposureCheck(actual, chance) == (expected.NextFloat() < chance));
        }
        CHECK(actual.NextU32() == expected.NextU32());
    }

    void TestOre() {
        Ground ground;
        ground.Fill(0, 15, 0, 31, 0, 15, Block("deepslate"));
        ground.Fill(0, 15, 20, 20, 0, 15, Block("air"));
        ground.Place(Ore("coal_ore", 17), {0, 24, 0});
        CHECK(ground.Count("deepslate_coal_ore") > 5 && ground.Count("coal_ore") == 0);
        ground.Place(Ore("diamond_ore", 7, 1.0f), {0, 20, 0});
        for (int x = 0; x < 16; ++x) {
            for (int z = 0; z < 16; ++z) {
                CHECK(!ground.Is(x, 19, z, "deepslate_diamond_ore"));
                CHECK(!ground.Is(x, 21, z, "deepslate_diamond_ore"));
            }
        }
    }

    void TestTree() {
        Ground ground;
        ground.Fill(8, 8, 63, 63, 8, 8, Block("grass_block"));
        ground.Place(Tree("oak", 4, 5), {8, 64, 8});
        for (int y = 64; y < 68; ++y) {
            CHECK(ground.Is(8, y, 8, "oak_log"));
        }
        CHECK(ground.Is(8, 63, 8, "dirt") && ground.Is(8, 68, 8, "oak_leaves"));
        ground.Place(Tree("oak", 4, 5), {4, 64, 4});
        CHECK(ground.Count("oak_log") == 0);
    }

    void TestSediment() {
        Ground ground;
        ground.Fill(2, 14, 63, 63, 2, 14, Block("dirt"));
        ground.Fill(2, 14, 64, 70, 2, 14, Block("water"));
        ground.Place(SedimentDisk("gravel", 6, 2), {8, 64, 8});
        CHECK(ground.Is(8, 63, 8, "gravel") && ground.Is(8, 62, 8, "stone") && ground.Is(8, 64, 8, "water"));
        ground.Place(SedimentDisk("gravel", 6, 2), {0, 64, 0});
        CHECK(ground.Count("gravel") == 0);
    }

    void TestWaterPlants() {
        Ground ground;
        ground.Fill(8, 8, 64, 72, 8, 8, Block("water"));
        ground.Place(Kelp(), {8, 100, 8});
        CHECK(ground.Is(8, 64, 8, "kelp") && ground.Is(8, 66, 8, "kelp") && ground.Is(8, 72, 8, "water"));
        CHECK(waterlog::IsWater(ground.out->GetLiquid(8, 64, 8)));
        ground.Place(Seagrass(), {8, 100, 8});
        CHECK(ground.Is(8, 64, 8, "seagrass") && waterlog::IsWater(ground.out->GetLiquid(8, 64, 8)));
        ground.Place(Kelp(), {4, 100, 4});
        CHECK(ground.Count("kelp") == 0);
    }

    void TestDripstone() {
        Ground ground;
        ground.Fill(8, 8, 70, 70, 8, 8, Block("stone"));
        ground.Place(PointedDripstone(), {8, 69, 8});
        CHECK(ground.Is(8, 70, 8, "dripstone_block") && ground.Is(8, 69, 8, "pointed_dripstone"));
        CHECK(Blocks::Get().Flag(ground.out->Get(8, 69, 8), "hanging"));
    }

    void TestRules() {
        const OverworldFeatures features(42);
        CHECK(features.Rules().size() == 49);
        Ground ground;
        for (ChunkColumn& column : ground.raw) {
            for (int x = 0; x < 16; ++x) {
                for (int z = 0; z < 16; ++z) {
                    column.Set(x, 63, z, Block("grass_block"));
                    column.SetBiome(x, z, 0, 1);
                }
            }
        }
        // The second chunk takes over what its neighbour already worked out.
        const OverworldFeatures shared(42);
        auto first = ground.Center().Clone(), second = ground.Center().Clone(),
             neighbour = ground.Center().Clone();
        features.Decorate({0, 0}, ground.region.data(), first);
        shared.Decorate({1, 0}, ground.region.data(), neighbour);
        shared.Decorate({0, 0}, ground.region.data(), second);
        bool same = true;
        for (int section = 0; section < kSections; ++section) {
            for (int i = 0; i < kCells; ++i) {
                const int x = i >> 8, z = (i >> 4) & 15, y = kMinY + section * 16 + (i & 15);
                same = same && first.Get(x, y, z) == second.Get(x, y, z);
            }
        }
        CHECK(same);
        ground.out = std::move(first);
        CHECK(ground.Count("coal_ore") > 0 && ground.Count("short_grass") > 5 && ground.Count("cactus") == 0);
    }
}

int main(int argc, char** argv) {
    if (argc != 2) {
        return 1;
    }
    const std::filesystem::path data(argv[1]);
    std::string error;
    if (!BlockCatalog::Instance().Load(data.string(), error)) {
        std::fprintf(stderr, "%s\n", error.c_str());
        return 1;
    }
    TestExposureDraws();
    TestOre();
    TestTree();
    TestSediment();
    TestWaterPlants();
    TestDripstone();
    TestRules();
    std::printf("overworld_feature_test: %d failed\n", g_failed);
    return g_failed ? 1 : 0;
}
