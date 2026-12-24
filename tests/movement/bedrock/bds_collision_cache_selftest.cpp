#include "world/movement/CollisionCache.hpp"
#include "../../support/TestData.hpp"

#include <gtest/gtest.h>
#include <bit>
#include <fstream>
#include <sstream>
#include <string>

using namespace perlin::physics::bds;

TEST(BedrockCollisionCache, AppendsTheSameRecords) {
    std::ifstream input(perlin::test::testData("movement/data/bds_collision_cache.txt"));
    ASSERT_TRUE(input);
    int cases = 0;
    std::string line;
    while (std::getline(input, line)) {
        if (line.empty() || line[0] == '#')
            continue;
        std::istringstream row(line);
        char kind;
        uint32_t oldCount, newCount, oldPreserve;
        ASSERT_TRUE(row >> kind >> std::hex >> oldCount >> newCount >> oldPreserve);
        ASSERT_EQ(kind, 'K');
        ASSERT_LE(oldCount, 16);
        ASSERT_LE(newCount, 16);
        ASSERT_LE(oldPreserve, 1);
        auto readBox = [&](CollisionBox& box) {
            for (float& value : box) {
                uint32_t word;
                if (!(row >> word))
                    return false;
                value = std::bit_cast<float>(word);
            }
            return true;
        };
        auto readMetadata = [&](CachedBlockMetadata& metadata) {
            if (!(row >> metadata.block))
                return false;
            for (int32_t& value : metadata.position) {
                uint32_t word;
                if (!(row >> word))
                    return false;
                value = std::bit_cast<int32_t>(word);
            }
            return true;
        };
        CollisionBox region;
        ASSERT_TRUE(readBox(region));
        CollisionCache cache;
        cache.preserveHorizontalMotion = oldPreserve != 0;
        std::vector<CollisionRecord> records;
        for (uint32_t i = 0; i < oldCount + newCount; ++i) {
            CollisionRecord record;
            uint32_t preserve;
            ASSERT_TRUE(readBox(record.box));
            ASSERT_TRUE(readMetadata(record.metadata));
            ASSERT_TRUE(row >> preserve);
            ASSERT_LE(preserve, 1);
            record.preserveHorizontalMotion = preserve != 0;
            if (i < oldCount) {
                cache.shapes.push_back(record.box);
                cache.blocks.push_back(record.metadata);
            } else {
                records.push_back(record);
            }
        }
        uint32_t expectedPreserve;
        ASSERT_TRUE(row >> expectedPreserve);
        ASSERT_LE(expectedPreserve, 1);
        AppendCollisionRecords(cache, region, records);
        SCOPED_TRACE(testing::Message() << "Collision cache case " << cases);
        EXPECT_EQ(cache.preserveHorizontalMotion, bool(expectedPreserve));
        for (int axis = 0; axis < 6; ++axis)
            EXPECT_EQ(std::bit_cast<uint32_t>(cache.region[axis]), std::bit_cast<uint32_t>(region[axis]));
        for (uint32_t i = 0; i < oldCount + newCount; ++i) {
            CollisionBox expectedBox;
            CachedBlockMetadata expectedMetadata;
            ASSERT_TRUE(readBox(expectedBox));
            ASSERT_TRUE(readMetadata(expectedMetadata));
            for (int axis = 0; axis < 6; ++axis)
                EXPECT_EQ(std::bit_cast<uint32_t>(cache.shapes[i][axis]),
                          std::bit_cast<uint32_t>(expectedBox[axis]));
            EXPECT_EQ(cache.blocks[i].block, expectedMetadata.block);
            EXPECT_EQ(cache.blocks[i].position, expectedMetadata.position);
        }
        std::string extra;
        ASSERT_FALSE(row >> extra);

        ++cases;
    }
    EXPECT_TRUE(input.eof());
    EXPECT_EQ(cases, 512);
}
