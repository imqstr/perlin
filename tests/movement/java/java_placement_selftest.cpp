#include "world/movement/java/Placement.hpp"

#include <gtest/gtest.h>
#include <map>
#include <tuple>

using namespace perlin::physics;
using namespace perlin::physics::interact;

namespace {

    struct Scene {
        std::map<std::tuple<int, int, int>, uint16_t> blocks;
        PlacementWorld world;

        explicit Scene(int topY = 255) {
            world.state = [this](Cell cell) {
                const auto found = blocks.find({cell.x, cell.y, cell.z});
                return found == blocks.end() ? uint16_t{0} : found->second;
            };
            world.light = [](Cell) {
                return 0;
            };
            world.mayEditOn = [](Cell) {
                return true;
            };
            world.player = {50, 0, 50, 51, 2, 51};
            world.topY = topY;
        }
        Scene(const Scene&) = delete;

        void put(int x, int y, int z, int id, int meta = 0) {
            blocks[{x, y, z}] = BlockState(id, meta);
        }
    };

    State playerAt(double x, double y, double z, float height) {
        State state;
        state.x = x;
        state.y = y;
        state.z = z;
        state.collisionHeight = height;
        return state;
    }

    PlacementResult use(const InteractionRules& rules, const Scene& scene, int item, BlockClick click,
                        int damage = 0) {
        return UseItemOnBlock(rules, scene.world, {item, 1, damage}, click);
    }

    bool placed(const PlacementResult& result, Cell at, uint16_t state) {
        return result.succeeded && result.changes.size() == 1 && result.changes[0].at == at &&
               result.changes[0].state == state;
    }

    // A block above the head of a crawling player, against a wall.
    bool fitsOverCrawler(const InteractionRules& rules, float height) {
        Scene scene;
        scene.put(1, 65, 0, block::Stone);
        scene.world.player = rules.body(playerAt(0.5, 64, 0.5, height));
        const BlockClick click{{1, 65, 0}, 4};
        const bool allowed = CanPlaceItemBlock(rules, scene.world, {block::Stone, 1, 0}, click);
        EXPECT_EQ(allowed, use(rules, scene, block::Stone, click).succeeded)
            << "both checks see the same player box";
        return allowed;
    }

    TEST(JavaPlacement, ChecksThePoseOfThePlayer) {
        EXPECT_FALSE(fitsOverCrawler(java1201Rules, 1.8f)) << "a standing player is in the way";
        EXPECT_TRUE(fitsOverCrawler(java1201Rules, 0.6f)) << "1.20.1 uses the height of the pose";
        EXPECT_TRUE(fitsOverCrawler(java1122Rules, 0.6f)) << "1.12.2 uses the height of the pose";
        EXPECT_FALSE(fitsOverCrawler(java189Rules, 0.6f)) << "1.8.9 players always stand";
    }

    TEST(JavaPlacement, RespectsTheBuildLimit) {
        for (const auto* rules : {&java189Rules, &java1201Rules}) {
            const bool tall = rules == &java1201Rules;
            Scene scene(tall ? 319 : 255);
            scene.put(0, 254, 0, block::Stone);
            const BlockClick top{{0, 254, 0}, 1};
            EXPECT_EQ(use(*rules, scene, block::Stone, top).succeeded, tall) << "a solid block at height 255";
            EXPECT_EQ(use(*rules, scene, item::OakDoor, top).succeeded, tall) << "a door at height 255";
        }
    }

    TEST(JavaPlacement, TorchesNeedAFullTop) {
        Scene scene;
        const BlockClick top{{0, 64, 0}, 1};
        const auto holdsTorch = [&](int id, int meta) {
            scene.put(0, 64, 0, id, meta);
            return use(java1122Rules, scene, block::Torch, top).succeeded;
        };
        EXPECT_TRUE(holdsTorch(block::PurpurSlab, 8)) << "a purpur slab holds a torch like any slab";
        EXPECT_FALSE(holdsTorch(block::PurpurSlab, 0));
        EXPECT_FALSE(holdsTorch(block::EndRod, 1)) << "end rods and crops hold no torch";
        EXPECT_FALSE(holdsTorch(block::Beetroots, 0));
        EXPECT_TRUE(holdsTorch(block::EndBricks, 0)) << "a full block holds a torch";
    }

    TEST(JavaPlacement, ItemsPlaceTheirBlocks) {
        const auto& rules = java189Rules;
        Scene scene;
        const BlockClick top{{0, 64, 0}, 1};
        const Cell above{0, 65, 0};
        scene.put(0, 64, 0, block::StoneSlab, 3);
        EXPECT_TRUE(placed(use(rules, scene, block::StoneSlab, top, 3), {0, 64, 0},
                           BlockState(block::DoubleStoneSlab, 3)))
            << "a matching slab completes the clicked one";
        scene.put(0, 64, 0, block::SnowLayer, 2);
        EXPECT_TRUE(
            placed(use(rules, scene, block::SnowLayer, top), {0, 64, 0}, BlockState(block::SnowLayer, 3)))
            << "snow adds a layer";
        scene.put(0, 64, 0, block::Farmland);
        EXPECT_TRUE(placed(use(rules, scene, item::Carrot, top), above, BlockState(block::Carrots)))
            << "a carrot is planted";
        EXPECT_FALSE(use(rules, scene, item::NetherWart, top).succeeded) << "nether wart needs soul sand";
        scene.put(0, 64, 0, block::Stone);
        EXPECT_EQ(use(rules, scene, item::IronDoor, top).changes.size(), 2) << "a door has two halves";
        const auto sign = use(rules, scene, item::Sign, top);
        EXPECT_TRUE(sign.succeeded) << "a sign waits for the server";
        EXPECT_TRUE(sign.changes.empty());
        EXPECT_FALSE(sign.usesItem);
        EXPECT_FALSE(use(rules, scene, item::FirstRecord, top).succeeded) << "a record needs a jukebox";
        scene.put(0, 64, 0, block::Jukebox);
        EXPECT_TRUE(use(rules, scene, item::FirstRecord, top).succeeded) << "a jukebox takes a record";
        scene.world.mayEditOn = [](Cell) {
            return false;
        };
        EXPECT_FALSE(use(rules, scene, block::Stone, top).succeeded) << "adventure players place nothing";
    }

    TEST(JavaPlacement, VersionsDifferInItemsAndBlocks) {
        EXPECT_EQ(java189Rules.item(item::IronSword).airUse, AirUse::Always)
            << "swords stop blocking after 1.8.9";
        EXPECT_EQ(java1122Rules.item(item::IronSword).airUse, AirUse::Never);
        EXPECT_FALSE(java189Rules.block(block::Concrete).item) << "concrete is new in 1.12.2";
        EXPECT_TRUE(java1122Rules.block(block::Concrete).item);
    }
}
