#include "world/level/block/BlockPalette.hpp"
#include "util/Json.hpp"
#include "../support/TestData.hpp"
#include <gtest/gtest.h>
#include <cstdlib>
#include <fstream>
#include <map>

using namespace perlin;

TEST(BlockPalette, SequentialIdsSkipUndeclaredBlocks) {
    std::ifstream file(perlin::test::sourcePath("resources/data/blocks/block_states.json"));
    const std::string text((std::istreambuf_iterator<char>(file)), {});
    auto& palette = BlockPalette::Instance();
    EXPECT_TRUE(palette.LoadServerStatesText(text, "block_states.json"));
    palette.SetSequential(true);
    // Until the version deltas load, the blocks 1.26.70 retired still count.
    EXPECT_EQ(palette.SequentialAir(), 18575) << "undeclared blocks shifted sequential air";
    EXPECT_EQ(palette.InternRuntime(18575), 0) << "sequential air rendered as a block";
    EXPECT_EQ(palette.RuntimeId(0), 18575) << "sequential air did not map back to its runtime ID";
    palette.SetSequential(false);
    EXPECT_FALSE(palette.Sequential()) << "leaving sequential mode kept its air ID";
    EXPECT_EQ(palette.SequentialAir(), -1);
    EXPECT_EQ(palette.RuntimeId(0), palette.NetworkId(0)) << "hashed air did not use its network ID";
    palette.SetSequential(true);
    EXPECT_TRUE(palette.Sequential()) << "sequential air was not restored";
    EXPECT_EQ(palette.SequentialAir(), 18575);

    const auto runtimeOf = [&](const char* name) {
        return palette.RuntimeId(palette.Intern(palette.FindHash(name, "", "")));
    };
    const int32_t andesite = runtimeOf("minecraft:andesite");
    const int32_t sandstone = runtimeOf("minecraft:sandstone");
    EXPECT_EQ(palette.Name(palette.InternRuntime(andesite)), "minecraft:andesite")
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

TEST(BlockPalette, StateHashesAndCustomRuns) {
    std::ifstream file(perlin::test::sourcePath("resources/data/blocks/block_states.json"));
    const std::string text((std::istreambuf_iterator<char>(file)), {});
    auto& palette = BlockPalette::Instance();

    const auto document = json::Document::Parse(text);
    ASSERT_TRUE(document.has_value()) << "invalid palette JSON";
    std::map<std::string, BlockPalette::CustomRun> declared;
    for (const auto record : document->root().items()) {
        std::vector<std::pair<std::string, BlockPalette::StateValue>> states;
        for (const auto [key, value] : record[size_t{2}].members()) {
            BlockPalette::StateValue state;
            const auto kind = value[size_t{0}].str();
            state.kind = kind == "b"   ? BlockPalette::StateValue::Bool
                         : kind == "i" ? BlockPalette::StateValue::Int
                                       : BlockPalette::StateValue::String;
            if (state.kind == BlockPalette::StateValue::String)
                state.s = value[size_t{1}].str();
            else
                state.i = static_cast<int32_t>(value[size_t{1}].integer());
            states.emplace_back(key, std::move(state));
        }
        EXPECT_EQ(BlockPalette::HashState(record[size_t{1}].str(), states), record[size_t{0}].integer())
            << "palette NBT types disagree with the canonical state hash";
        if (record[size_t{3}].boolean(false)) {
            const auto name = record[size_t{1}].str();
            auto& run = declared[name];
            run.name = name;
            run.hashes.push_back(static_cast<int32_t>(record[size_t{0}].integer()));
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
    palette.TruncateSequence();
    EXPECT_EQ(palette.SequentialAir(), 18575) << "previous server's definitions survived reconnect";
}

TEST(BlockPalette, FollowsTheProtocolVersion) {
    auto& palette = BlockPalette::Instance();
    std::ifstream versionsFile(perlin::test::sourcePath("resources/data/blocks/block_versions.json"));
    const std::string versions((std::istreambuf_iterator<char>(versionsFile)), {});
    EXPECT_TRUE(palette.LoadVersionDeltas(versions));
    const auto fireStates = [&] {
        int fire = 0;
        for (int32_t id = 0; id < 24000; id++)
            if (palette.Name(palette.InternRuntime(id)) == "minecraft:fire")
                fire++;
        return fire;
    };
    palette.UseProtocol(2259);
    EXPECT_EQ(palette.SequentialAir(), 18571) << "the current protocol lost its native IDs";
    EXPECT_EQ(palette.SequenceCount(), 23401) << "the sequential palette omitted native wall states";
    EXPECT_EQ(palette.InternRuntime(18571), 0) << "1.26.70 air rendered as a block";
    EXPECT_EQ(palette.Name(palette.InternRuntime(3379)), "minecraft:andesite")
        << "the native wall states shifted the andesite ID";
    EXPECT_EQ(palette.Name(palette.InternRuntime(4147)), "minecraft:calcite_wall")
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

TEST(BlockPalette, LadderPlacement) {
    auto& palette = BlockPalette::Instance();
    for (const int version : {944, 975, 1001, 2168, 2193, 2225, 2259}) {
        palette.UseProtocol(version);
        for (const bool sequential : {false, true}) {
            palette.SetSequential(sequential);
            for (int face = 2; face <= 5; ++face) {
                const uint16_t placed = palette.LadderFacing(face);
                EXPECT_EQ(palette.Name(placed), "minecraft:ladder")
                    << "ladder placement resolved to another block";
                EXPECT_EQ(palette.StateInt(placed, "facing_direction", -1), face)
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
