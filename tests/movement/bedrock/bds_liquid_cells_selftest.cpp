#include "world/movement/FluidState.hpp"
#include "../../support/TestData.hpp"

#include <gtest/gtest.h>
#include <array>
#include <bit>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

using namespace perlin::physics::bds;

TEST(BedrockLiquidCells, MatchTheServer) {
    std::ifstream input(perlin::test::testData("movement/data/bds_liquid_cells.txt"));
    ASSERT_TRUE(input);
    std::string line;
    int cases = 0;
    while (std::getline(input, line)) {
        if (line.empty() || line[0] == '#')
            continue;
        std::istringstream row(line);
        char kind;
        std::array<uint32_t, 11> words;
        ASSERT_TRUE(row >> kind >> std::hex);
        ASSERT_EQ(kind, 'Q');
        for (auto& word : words)
            ASSERT_TRUE(row >> word);
        ASSERT_LE(words[7], 1);
        ASSERT_LE(words[9], 1);
        ASSERT_LE(words[10], 256);
        std::vector<BlockPosition> expectedQueries(words[10]);
        for (auto& position : expectedQueries)
            for (auto& coordinate : position) {
                uint32_t word;
                ASSERT_TRUE(row >> word);
                coordinate = std::bit_cast<int32_t>(word);
            }
        uint32_t recordCount;
        ASSERT_TRUE(row >> recordCount);
        ASSERT_LE(recordCount, 256);
        std::vector<std::array<uint32_t, 4>> expectedRecords(recordCount);
        for (auto& record : expectedRecords)
            for (auto& word : record)
                ASSERT_TRUE(row >> word);
        std::string extra;
        ASSERT_FALSE(row >> extra);
        CollisionBox bounds;
        for (int i = 0; i < 6; ++i)
            bounds[i] = std::bit_cast<float>(words[i]);
        std::vector<BlockPosition> queries;
        std::vector<std::array<uint32_t, 4>> records;
        const bool found = CollectLiquidCells(
            bounds, words[6], words[7],
            [&](BlockPosition position) {
                queries.push_back(position);
                constexpr std::array<uint32_t, 4> materials{0, 5, 6, 25};
                const auto x = static_cast<uint32_t>(position[0]), y = static_cast<uint32_t>(position[1]),
                           z = static_cast<uint32_t>(position[2]);
                return materials[(x * 3 + y * 5 + z * 7 + words[8]) & 3];
            },
            [&](BlockPosition position, uint8_t faces) {
                records.push_back({static_cast<uint32_t>(position[0]), static_cast<uint32_t>(position[1]),
                                   static_cast<uint32_t>(position[2]), faces});
            });
        EXPECT_EQ(found, bool(words[9])) << "BDS liquid collector case " << cases;
        EXPECT_EQ(queries, expectedQueries) << "BDS liquid collector case " << cases;
        EXPECT_EQ(records, expectedRecords) << "BDS liquid collector case " << cases;
        ++cases;
    }
    EXPECT_TRUE(input.eof());
    EXPECT_EQ(cases, 512);
}
