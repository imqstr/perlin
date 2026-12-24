#include "world/level/block/BlockPalette.hpp"
#include "util/Json.hpp"
#include "../support/TestData.hpp"
#include <gtest/gtest.h>
#include <cstdlib>
#include <fstream>
#include <map>

using namespace perlin;

namespace {
    std::string readBlocks(std::string_view name) {
        std::ifstream file(perlin::test::sourcePath("resources/data/blocks/").append(name));
        return {std::istreambuf_iterator<char>(file), {}};
    }
}

class BlockPaletteTest : public testing::Test {
protected:
    static void SetUpTestSuite() {
        const auto versions = readBlocks("block_versions.json");
        ASSERT_TRUE(BlockRegistry::Instance().Load(readBlocks("block_states.json"), versions));
        ASSERT_TRUE(BlockPalette::Instance().LoadVersions(versions));
    }

    BlockRegistry& registry = BlockRegistry::Instance();
    BlockPalette& palette = BlockPalette::Instance();
};

TEST_F(BlockPaletteTest, OnlyCurrentBlocksHaveAState) {
    EXPECT_TRUE(registry.Default("minecraft:stone"));
    EXPECT_FALSE(registry.Default("minecraft:disc_press")) << "a block that 1.26.70 removed";
    EXPECT_LT(registry.Size(), 0x8000) << "the vanilla states leave no room for the generator's water bit";
}

TEST_F(BlockPaletteTest, SequentialIdsSkipUndeclaredBlocks) {
    palette.SetSequential(true);
    // Before a session names its version, the blocks 1.26.70 retired still count.
    EXPECT_EQ(palette.SequentialAir(), 18575) << "undeclared blocks shifted sequential air";
    EXPECT_EQ(palette.InternRuntime(18575), 0) << "sequential air rendered as a block";
    EXPECT_EQ(palette.RuntimeId(0), 18575) << "sequential air did not map back to its runtime ID";
    palette.SetSequential(false);
    EXPECT_FALSE(palette.Sequential()) << "leaving sequential mode kept its air ID";
    EXPECT_EQ(palette.SequentialAir(), -1);
    EXPECT_EQ(palette.RuntimeId(0), registry.Hash(0)) << "hashed air did not use its network ID";
    palette.SetSequential(true);
    EXPECT_TRUE(palette.Sequential()) << "sequential air was not restored";
    EXPECT_EQ(palette.SequentialAir(), 18575);

    const auto runtimeOf = [&](const char* name) {
        return palette.RuntimeId(registry.FindState(name));
    };
    const int32_t andesite = runtimeOf("minecraft:andesite");
    const int32_t sandstone = runtimeOf("minecraft:sandstone");
    EXPECT_EQ(registry.Name(palette.InternRuntime(andesite)), "minecraft:andesite")
        << "andesite runtime ID did not resolve";
    EXPECT_EQ(palette.PlacementRuntimeId("minecraft:andesite", andesite), andesite)
        << "a matching held block was not placed as sent";
    EXPECT_EQ(palette.PlacementRuntimeId("minecraft:andesite", sandstone), andesite)
        << "an andesite item whose block ID names sandstone predicted sandstone";
    const int32_t wheat = runtimeOf("minecraft:wheat");
    EXPECT_EQ(palette.PlacementRuntimeId("minecraft:wheat_seeds", wheat), wheat)
        << "an item placing a block of another name lost its block";
    EXPECT_EQ(palette.PlacementRuntimeId("minecraft:oak_stairs", sandstone), 0)
        << "a block whose state cannot be chosen was predicted anyway";
}

TEST_F(BlockPaletteTest, StateHashesAndCustomRuns) {

    palette.SetSequential(true);
    const auto text = readBlocks("block_states.json");
    const auto document = json::Document::Parse(text);
    ASSERT_TRUE(document.has_value()) << "invalid palette JSON";
    std::map<std::string, BlockPalette::CustomRun> declared;
    for (const auto record : document->root().items()) {
        const auto name = record[size_t{1}].str();
        const auto hash = static_cast<int32_t>(record[size_t{0}].integer());
        const auto id = registry.Lookup(hash);
        ASSERT_TRUE(id) << name;
        EXPECT_EQ(registry.Name(*id), name);
        EXPECT_EQ(BlockNetworkHash(name, registry.States(*id)), hash)
            << "palette NBT types disagree with the canonical state hash";
        if (record[size_t{3}].boolean(false)) {
            auto& run = declared[name];
            run.name = name;
            run.hashes.push_back(hash);
        }
    }
    EXPECT_EQ(declared.size(), 125) << "unexpected 1.26.70 data-driven definitions";
    std::vector<BlockPalette::CustomRun> runs;
    runs.reserve(declared.size());
    for (auto& [name, run] : declared)
        runs.push_back(std::move(run));
    palette.InsertCustomRuns(std::move(runs));
    EXPECT_EQ(palette.SequentialAir(), 19892) << "declared vanilla definitions did not restore native IDs";
    EXPECT_EQ(palette.InternRuntime(19892), 0) << "native air did not resolve";
    palette.InsertCustomRuns({});
    EXPECT_EQ(palette.SequentialAir(), 18575) << "previous server's definitions survived reconnect";
}

TEST_F(BlockPaletteTest, FollowsTheProtocolVersion) {
    const auto fireStates = [&] {
        int fire = 0;
        for (int32_t id = 0; id < 24000; id++)
            if (registry.Name(palette.InternRuntime(id)) == "minecraft:fire")
                fire++;
        return fire;
    };
    palette.SetSequential(true);
    palette.UseProtocol(2259);
    EXPECT_EQ(palette.SequentialAir(), 18571) << "the current protocol lost its native IDs";
    EXPECT_EQ(palette.SequenceCount(), 23401) << "the sequential palette omitted native wall states";
    EXPECT_EQ(palette.InternRuntime(18571), 0) << "1.26.70 air rendered as a block";
    EXPECT_EQ(registry.Name(palette.InternRuntime(3379)), "minecraft:andesite")
        << "the native wall states shifted the andesite ID";
    EXPECT_EQ(registry.Name(palette.InternRuntime(4147)), "minecraft:calcite_wall")
        << "the server must not need to announce native calcite walls";
    EXPECT_EQ(fireStates(), 512) << "1.26.70 fire should have 512 states";
    palette.UseProtocol(2225);
    EXPECT_EQ(palette.SequentialAir(), 17713) << "1.26.60 air is not where a 1.26.60 server puts it";
    EXPECT_EQ(fireStates(), 512) << "1.26.60 fire should have 512 states";
    palette.UseProtocol(2193);
    EXPECT_EQ(palette.SequentialAir(), 15844) << "1.26.50 air is not where a 1.26.50 server puts it";
    EXPECT_EQ(fireStates(), 16) << "1.26.50 fire should have 16 states";
    palette.UseProtocol(2168);
    EXPECT_EQ(palette.SequentialAir(), 13629) << "1.26.40 air is not where a 1.26.40 server puts it";
    palette.UseProtocol(944);
    EXPECT_EQ(palette.SequentialAir(), 12531) << "1.26.10 air is not where a 1.26.10 server puts it";
    palette.UseProtocol(2259);
    EXPECT_EQ(palette.SequentialAir(), 18571)
        << "switching back to the current protocol did not restore its IDs";
}

TEST_F(BlockPaletteTest, StatesFollowTheOrderOfTheGame) {
    palette.UseProtocol(2259);
    palette.SetSequential(true);
    const auto state = [&](const char* name, int offset, const char* key) {
        const int32_t first = palette.RuntimeId(registry.GameStates(name).front());
        return registry.StateInt(palette.InternRuntime(first + offset), key, -1);
    };
    EXPECT_EQ(state("minecraft:oak_fence", 1, "minecraft:connection_north"), 1);
    EXPECT_EQ(state("minecraft:oak_fence", 2, "minecraft:connection_east"), 1);
    EXPECT_EQ(state("minecraft:oak_fence", 4, "minecraft:connection_south"), 1);
    EXPECT_EQ(state("minecraft:oak_fence", 8, "minecraft:connection_west"), 1);
    EXPECT_EQ(state("minecraft:glass_pane", 1, "minecraft:connection_north"), 1);
    EXPECT_EQ(state("minecraft:redstone_wire", 15, "redstone_signal"), 15);
    EXPECT_EQ(state("minecraft:scaffolding", 8, "stability_check"), 1);
    EXPECT_EQ(state("minecraft:scaffolding", 8, "stability"), 0);
    EXPECT_EQ(state("minecraft:powered_repeater", 16, "locked"), 1);
}

TEST_F(BlockPaletteTest, LadderPlacement) {
    for (const int version : {944, 975, 1001, 2168, 2193, 2225, 2259}) {
        palette.UseProtocol(version);
        for (const bool sequential : {false, true}) {
            palette.SetSequential(sequential);
            for (int face = 2; face <= 5; ++face) {
                const uint16_t placed = palette.LadderFacing(face);
                EXPECT_EQ(registry.Name(placed), "minecraft:ladder")
                    << "ladder placement resolved to another block";
                EXPECT_EQ(registry.StateInt(placed, "facing_direction", -1), face)
                    << "ladder placement used the wrong face";
                EXPECT_EQ(palette.InternRuntime(palette.RuntimeId(placed)), placed)
                    << "ladder facing does not round trip through the active runtime palette";
            }
        }
    }
    EXPECT_EQ(palette.LadderFacing(0), 0) << "a ladder can only be placed on horizontal faces";
    EXPECT_EQ(palette.LadderFacing(1), 0);
    EXPECT_EQ(palette.LadderFacing(6), 0);
}
