#include "world/movement/InsideQuery.hpp"
#include "../../support/TestData.hpp"
#include <gtest/gtest.h>
#include <bit>
#include <fstream>
#include <sstream>
#include <string>

using namespace perlin::physics::bds;

TEST(BedrockInsideQuery, VisitsTheSameCells) {
    std::ifstream input(perlin::test::testData("movement/data/bds_inside_query.txt"));
    ASSERT_TRUE(input);
    std::string line;
    int traversal = 0, readiness = 0;
    const auto position = [](std::istringstream& row, BlockPosition& out) {
        for (auto& value : out) {
            uint32_t word;
            if (!(row >> word))
                return false;
            value = std::bit_cast<int32_t>(word);
        }
        return true;
    };
    while (std::getline(input, line)) {
        if (line.empty() || line[0] == '#')
            continue;
        std::istringstream row(line);
        char kind;
        ASSERT_TRUE(row >> kind >> std::hex);
        if (kind == 'T') {
            std::array<uint32_t, 11> words{};
            for (auto& word : words)
                ASSERT_TRUE(row >> word);
            ASSERT_LE(words[0], 1);
            ASSERT_LE(words[1], 1);
            ASSERT_LE(words[9], 1);
            ASSERT_LE(words[10], 1);
            std::vector<std::array<uint32_t, 6>> expectedRegions(words[10]), regions;
            for (auto& region : expectedRegions)
                for (auto& word : region)
                    ASSERT_TRUE(row >> word);
            uint32_t count;
            ASSERT_TRUE(row >> count);
            ASSERT_LE(count, 4096);
            std::vector<BlockPosition> expectedCells(count), cells;
            for (auto& cell : expectedCells)
                ASSERT_TRUE(position(row, cell));
            uint32_t visits;
            ASSERT_TRUE(row >> visits);
            ASSERT_EQ(visits, count);
            for (uint32_t i = 0; i < visits; ++i) {
                uint64_t block;
                BlockPosition cell;
                ASSERT_TRUE(row >> block);
                ASSERT_TRUE(position(row, cell));
                ASSERT_EQ(block, 0x10000000ULL + 0x5000 + ((i + 1) % 8) * 8);
                ASSERT_EQ(cell, expectedCells[i]);
            }
            const auto f = [&](int i) {
                return std::bit_cast<float>(words[i]);
            };
            const bool result = CollectInsideCells(
                {f(3), f(4), f(5), f(6), f(7), f(8)}, f(2), words[0],
                [&](const CollisionBox& box) {
                    std::array<uint32_t, 6> bits;
                    for (int axis = 0; axis < 6; ++axis)
                        bits[axis] = std::bit_cast<uint32_t>(box[axis]);
                    regions.push_back(bits);
                    return words[1] != 0;
                },
                [&](int32_t x, int32_t y, int32_t z) {
                    cells.push_back({x, y, z});
                });
            SCOPED_TRACE(testing::Message() << "Traversal case " << traversal);
            EXPECT_EQ(result, bool(words[9]));
            EXPECT_EQ(regions, expectedRegions);
            EXPECT_EQ(cells, expectedCells);
            ++traversal;
        } else if (kind == 'R') {
            std::array<uint32_t, 10> words{};
            for (auto& word : words)
                ASSERT_TRUE(row >> word);
            ASSERT_LE(words[0], 4);
            ASSERT_LE(words[1], 1);
            ASSERT_LE(words[8], 1);
            ASSERT_LE(words[9], 4096);
            std::vector<std::array<int32_t, 2>> expected(words[9]), visited;
            for (auto& cell : expected)
                for (auto& value : cell) {
                    uint32_t word;
                    ASSERT_TRUE(row >> word);
                    value = std::bit_cast<int32_t>(word);
                }
            const auto f = [&](int i) {
                return std::bit_cast<float>(words[i]);
            };
            const bool result =
                InsideRegionReady({f(2), f(3), f(4), f(5), f(6), f(7)}, words[1], [&](int32_t x, int32_t z) {
                    visited.push_back({x, z});
                    ChunkCollisionState chunk;
                    chunk.exists = words[0] != 1 && (words[0] != 2 || !((x + z) & 1)) &&
                                   (words[0] != 4 || visited.size() <= 2);
                    chunk.field5352 = words[0] == 3;
                    return chunk;
                });
            SCOPED_TRACE(testing::Message() << "Readiness case " << readiness);
            EXPECT_EQ(result, bool(words[8]));
            EXPECT_EQ(visited, expected);
            ++readiness;
        } else
            FAIL();
        std::string extra;
        ASSERT_FALSE(row >> extra);
    }
    EXPECT_TRUE(input.eof());
    EXPECT_EQ(traversal, 804);
    EXPECT_EQ(readiness, 512);
}
