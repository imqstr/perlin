#include "client/systems/multiplayer/PackStackOrder.hpp"
#include "client/systems/renderer/WeatherClimate.hpp"
#include "client/systems/renderer/gpu/pack/PackAttachmentRouting.hpp"
#include "client/systems/javashaders/ShaderUsage.hpp"
#include "world/level/chunk/ChunkCodec.hpp"
#include <gtest/gtest.h>
#include <algorithm>
#include <array>
#include <limits>
#include <random>
#include <string>
#include <vector>

using namespace perlin;
namespace {
    TEST(WinterRendering, PackOrder) {
        struct Offer {
            std::string uuid, version, label;
        };
        struct Entry {
            std::string uuid, version;
        };
        const std::vector<Offer> offers{{"winter", "1.0.0", "blue"},
                                        {"hub", "1.0.0", "yellow"},
                                        {"winter", "2.0.0", "other"},
                                        {"unused", "1.0.0", "unused"}};
        const std::vector<Entry> stack{{"winter", "1.0.0"}, {"HUB", "1.0.0"}};
        int missing = 0;
        auto miss = [&](const Entry&) {
            ++missing;
        };
        auto ordered = packstack::Order(offers, stack, miss);
        ASSERT_EQ(ordered.size(), 2) << "stack order overrides offer order";
        EXPECT_EQ(ordered.front().label, "yellow");
        EXPECT_EQ(ordered.back().label, "blue");
        EXPECT_EQ(missing, 0) << "both exact versions matched";
        ordered = packstack::Order(offers, std::vector<Entry>{{"winter", "3.0.0"}}, miss);
        EXPECT_TRUE(ordered.empty()) << "never silently substitute wrong revision";
        EXPECT_EQ(missing, 1);
        ordered = packstack::Order(offers, std::vector<Entry>{}, miss);
        EXPECT_TRUE(ordered.empty()) << "empty stack excludes unselected downloads";
        ordered = packstack::Order(
            offers, std::vector<Entry>{{"winter", "1.0.0"}, {"hub", "1.0.0"}, {"winter", "1.0.0"}}, miss);
        ASSERT_EQ(ordered.size(), 2) << "first duplicate occurrence wins";
        EXPECT_EQ(ordered.back().label, "blue");
    }

    TEST(WinterRendering, BiomeStorage) {
        ChunkCodec::BiomeCells cells{};
        size_t used = 0;
        const uint8_t repeat = 0xff;
        EXPECT_FALSE(ChunkCodec::ParseBiomeStorage(&repeat, 1, used, cells, false))
            << "reject first-section repeat";
        EXPECT_EQ(used, 0);
        const uint8_t cold[] = {1, 24}; // numeric palette biome 12 (ice plains)
        EXPECT_TRUE(ChunkCodec::ParseBiomeStorage(cold, sizeof(cold), used, cells, false))
            << "uniform cold section";
        EXPECT_EQ(used, sizeof(cold));
        EXPECT_TRUE(std::ranges::all_of(cells, [](uint8_t id) {
            return id == 12;
        })) << "uniform biome expanded";
        for (int section = 1; section < 24; ++section) {
            EXPECT_TRUE(ChunkCodec::ParseBiomeStorage(&repeat, 1, used, cells, true))
                << "reuse preceding biome storage";
            EXPECT_EQ(used, 1);
            EXPECT_TRUE(std::ranges::all_of(cells, [](uint8_t id) {
                return id == 12;
            })) << "cold climate survives all repeated sections";
        }
        std::mt19937 rng(8913);
        for (int trial = 0; trial < 128; ++trial) {
            ChunkCodec::CellIds ids;
            for (auto& id : ids)
                id = static_cast<int>(rng() % (1 + trial));
            std::vector<uint8_t> encoded;
            ChunkCodec::WriteStorage(encoded, ids);
            EXPECT_TRUE(ChunkCodec::ParseBiomeStorage(encoded.data(), encoded.size(), used, cells, false))
                << "mixed biome section decodes";
            EXPECT_EQ(used, encoded.size());
            EXPECT_TRUE(std::equal(ids.begin(), ids.end(), cells.begin())) << "mixed biome values preserved";
            const auto before = cells;
            EXPECT_TRUE(ChunkCodec::ParseBiomeStorage(&repeat, 1, used, cells, true))
                << "mixed storage repeats losslessly";
            EXPECT_EQ(cells, before);
            EXPECT_FALSE(ChunkCodec::ParseBiomeStorage(encoded.data(), encoded.size() - 1, used, cells, true))
                << "truncated storage preserves prior section";
            EXPECT_FALSE(used);
            EXPECT_EQ(cells, before);
        }
    }

    TEST(WinterRendering, Climate) {
        constexpr int dry = 0, rain = 1, snow = 2;
        const auto coldServer =
            ResolveWeatherClimateByName(BiomeWeather{-0.3f, 0.5f, true}, nullptr, "minecraft:plains", false);
        EXPECT_EQ(BiomeWeatherKind(coldServer, 64, false), snow)
            << "server climate overrides warm local biome";
        EXPECT_EQ(BiomeWeatherKind({0.15f, 0.5f, true}, 64, false), rain) << "temperature threshold";
        EXPECT_EQ(BiomeWeatherKind({-0.5f, 0.5f, false}, 64, false), dry) << "dry biome has no precipitation";
        EXPECT_EQ(BiomeWeatherKind({0.3f, 0.5f, true}, 240, true), snow)
            << "Java-specific altitude approximation";
        EXPECT_EQ(BiomeWeatherKind({0.3f, 0.5f, true}, 240, false), rain);
        EXPECT_FALSE(ValidBiomeWeather({std::numeric_limits<float>::quiet_NaN(), 0.5f, true}))
            << "invalid climate rejected";
        EXPECT_EQ(BiomeWeatherKind(ResolveWeatherClimateByName({}, nullptr, "minecraft:ice_plains", false),
                                   64, false),
                  snow)
            << "vanilla Bedrock alias fallback";
        EXPECT_EQ(BiomeWeatherKind(ResolveWeatherClimateByName({}, nullptr, "minecraft:cold_taiga", false),
                                   64, false),
                  snow)
            << "cold taiga fallback";
        EXPECT_EQ(
            BiomeWeatherKind(ResolveWeatherClimateByName({}, nullptr, "minecraft:desert", false), 64, false),
            dry)
            << "dry biome fallback";
    }

    TEST(WinterRendering, Attachments) {
        std::vector<unsigned> routed;
        const std::array<unsigned, 4> targets{10, 20, 0, 10};
        const auto resolve = [&](int index) {
            return targets[index];
        };
        const auto route = [&](std::vector<int> indices) {
            return gpu::ResolvePackAttachments(indices, targets.size(), 4, resolve, routed);
        };
        EXPECT_TRUE(route({1})) << "sparse shadow target 1 stays target 1";
        EXPECT_EQ(routed, std::vector<unsigned>{20});
        EXPECT_TRUE(route({1, 0})) << "preserve reversed MRT routing";
        EXPECT_EQ(routed, (std::vector<unsigned>{20, 10}));
        EXPECT_FALSE(route({0, 3})) << "reject duplicate physical attachment";
        EXPECT_TRUE(routed.empty());
        EXPECT_FALSE(route({2})) << "reject missing allocation";
        EXPECT_TRUE(routed.empty());
        EXPECT_FALSE(route({-1})) << "reject invalid index";
        EXPECT_TRUE(routed.empty());
        EXPECT_FALSE(route({4})) << "reject out of range index";
        EXPECT_TRUE(routed.empty());
        EXPECT_TRUE(route({})) << "depth-only pass legal";
        EXPECT_TRUE(routed.empty());
        EXPECT_FALSE(route({0, 1, 2, 3, 0})) << "reject excessive MRT count";
    }

    TEST(WinterRendering, FragmentOutputs) {
        EXPECT_EQ(jshader::FragmentOutputCount("void main(){gl_FragDepth=1.;}"), 0)
            << "depth-only source needs no color target";
        EXPECT_EQ(jshader::FragmentOutputCount("void main(){gl_FragData[1]=vec4(1.);}"), 2)
            << "legacy fragment output count";
        EXPECT_EQ(
            jshader::FragmentOutputCount("layout(location=1) out vec4 color; void main(){color=vec4(1.);}"),
            2)
            << "explicit modern fragment location";
        EXPECT_EQ(jshader::FragmentOutputCount("out vec4 a; out vec4 b; void f(out vec4 c){}"), 2)
            << "implicit outputs exclude helper arguments";
        EXPECT_EQ(jshader::FragmentOutputCount("// gl_FragData[15]\nvoid main(){}"), 0)
            << "comments do not allocate unused targets";
        EXPECT_EQ(jshader::FragmentOutputCount("#define OUTPUT gl_FragData[i]\n"), 2)
            << "macro preserves the fallback outputs";
        EXPECT_EQ(jshader::FragmentOutputCount("layout(location=2) out vec4 a; out vec4 b;"), 4)
            << "implicit output follows explicit range";
    }
}
