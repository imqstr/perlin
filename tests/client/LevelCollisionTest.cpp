#include "SelfTestGlobals.hpp"
#include "client/systems/blocks/BlockCollision.hpp"
#include "client/systems/blocks/BlockEntities.hpp"
#include "world/level/Level.hpp"
#include "world/level/block/Blocks.hpp"

#include <gtest/gtest.h>

using namespace perlin;

namespace {
    uint16_t flowingWater(int depth) {
        return test::G().blockRegistry.Intern("minecraft:flowing_water",
                                              {{"liquid_depth", static_cast<int32_t>(depth)}});
    }

    struct Pond {
        Level level;
        LevelCollision world{level, nullptr};

        Pond() {
            level.EnsureChunk(0, 0);
        }
        physics::BlockShape put(const char* name, uint16_t liquid = 0) {
            level.SetBlock(1, 64, 1, test::G().blockRegistry.Intern(name, {}));
            level.SetLiquid(1, 64, 1, liquid);
            return world.Query(1, 64, 1);
        }
    };
}

TEST(LevelCollision, ReadsTheLiquidOfTheWaterLayer) {
    Pond pond;
    for (const char* name : {"minecraft:kelp", "minecraft:seagrass", "minecraft:bubble_column"}) {
        const auto wet = pond.put(name, flowingWater(3));
        EXPECT_EQ(wet.fluid, 1) << name;
        EXPECT_EQ(wet.fluidDepth, 3) << name;
        EXPECT_EQ(pond.put(name).fluidDepth, 0) << name << " alone counts as a source";
    }
    EXPECT_EQ(pond.put("minecraft:bubble_column", flowingWater(0)).bubbleColumn, 1);
}

TEST(LevelCollision, SignsHoldLiquidAndCarpetsDoNot) {
    Pond pond;
    EXPECT_TRUE(pond.put("minecraft:wall_sign").WallForLiquid().stopsFlow);
    EXPECT_FALSE(pond.put("minecraft:white_carpet").WallForLiquid().stopsFlow);
    EXPECT_TRUE(pond.put("minecraft:stone").WallForLiquid().stopsFlow);
}

TEST(BlockEntityStore, AChunkTakesOnlyItsOwnBlocksAlong) {
    json::Value sign;
    std::string error;
    ASSERT_TRUE(json::Value::Parse(R"({"id":"Sign"})", sign, error));
    BlockEntityStore store;
    store.Set(-1, -60, -16, sign);
    store.Set(-17, -60, -16, sign);
    store.Set(0, 319, 0, sign);
    store.SetLidOpen(-1, -60, -16, true);

    store.RemoveChunk(-1, -1);
    BlockEntity found;
    EXPECT_FALSE(store.Get(-1, -60, -16, found));
    EXPECT_TRUE(store.OpenLids().empty());
    EXPECT_TRUE(store.Get(-17, -60, -16, found));
    EXPECT_TRUE(store.Get(0, 319, 0, found));
    EXPECT_EQ(store.Size(), 2);
}
