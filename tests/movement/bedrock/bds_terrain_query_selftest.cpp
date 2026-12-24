#include "world/movement/WorldCollision.hpp"
#include "../../support/TestData.hpp"

#include <gtest/gtest.h>
#include <bit>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

using namespace perlin::physics::bds;

TEST(BedrockTerrainQuery, VisitsTheSameCells) {
    std::ifstream input(perlin::test::testData("movement/data/bds_terrain_query.txt"));
    ASSERT_TRUE(input);
    int cases = 0;
    std::string line;
    while (std::getline(input, line)) {
        if (line.empty() || line[0] == '#')
            continue;
        std::istringstream row(line);
        char kind;
        uint32_t low, high, mode;
        ASSERT_TRUE(row >> kind >> std::hex >> low >> high >> mode);
        ASSERT_EQ(kind, 'T');
        ASSERT_LE(mode, 2);
        CollisionBox bounds;
        for (auto& value : bounds) {
            uint32_t word;
            ASSERT_TRUE(row >> word);
            value = std::bit_cast<float>(word);
        }
        uint32_t count;
        ASSERT_TRUE(row >> count);
        ASSERT_LE(count, 1024);
        std::vector<std::array<uint32_t, 2>> expectedColumns(count), columns;
        for (auto& pos : expectedColumns)
            ASSERT_TRUE(row >> pos[0] >> pos[1]);
        ASSERT_TRUE(row >> count);
        ASSERT_LE(count, 8192);
        std::vector<std::array<uint32_t, 3>> expectedCells(count), cells;
        for (auto& pos : expectedCells)
            ASSERT_TRUE(row >> pos[0] >> pos[1] >> pos[2]);
        ASSERT_TRUE(row >> count);
        ASSERT_LE(count, 1);
        std::vector<std::array<uint32_t, 6>> expectedBoundaries(count), boundaries;
        for (auto& box : expectedBoundaries)
            for (auto& word : box)
                ASSERT_TRUE(row >> word);
        std::string extra;
        ASSERT_FALSE(row >> extra);
        const auto minimum = std::bit_cast<int32_t>(low), maximum = std::bit_cast<int32_t>(high);
        ASSERT_GE(minimum, INT16_MIN);
        ASSERT_LE(minimum, INT16_MAX);
        ASSERT_GE(maximum, INT16_MIN);
        ASSERT_LE(maximum, INT16_MAX);
        CollectTerrainCells(
            bounds, {static_cast<int16_t>(minimum), static_cast<int16_t>(maximum)},
            [&](int32_t x, int32_t z) {
                columns.push_back({std::bit_cast<uint32_t>(x), std::bit_cast<uint32_t>(z)});
                return mode == 0 || (mode == 2 && !(((x >> 4) + (z >> 4)) & 1));
            },
            [&](int32_t x, int32_t y, int32_t z) {
                cells.push_back(
                    {std::bit_cast<uint32_t>(x), std::bit_cast<uint32_t>(y), std::bit_cast<uint32_t>(z)});
            },
            [&](const CollisionBox& box) {
                std::array<uint32_t, 6> words{};
                for (int i = 0; i < 6; ++i)
                    words[i] = std::bit_cast<uint32_t>(box[i]);
                boundaries.push_back(words);
            });
        EXPECT_EQ(columns, expectedColumns) << "Terrain-query case " << cases;
        EXPECT_EQ(cells, expectedCells) << "Terrain-query case " << cases;
        EXPECT_EQ(boundaries, expectedBoundaries) << "Terrain-query case " << cases;
        ++cases;
    }
    EXPECT_TRUE(input.eof());
    EXPECT_EQ(cases, 382);
}
