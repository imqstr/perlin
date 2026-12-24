#include "world/movement/JumpRequests.hpp"
#include "../../support/TestData.hpp"

#include <gtest/gtest.h>
#include <array>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

using namespace perlin::physics::bds;

TEST(BedrockJumpPermission, MatchesTheServer) {
    std::ifstream input(perlin::test::testData("movement/data/bds_jump_predicate.txt"));
    ASSERT_TRUE(input);
    std::string line;
    int cases = 0;
    while (std::getline(input, line)) {
        if (line.empty() || line[0] == '#')
            continue;
        std::istringstream row(line);
        char kind;
        std::array<uint32_t, 6> words;
        ASSERT_TRUE(row >> kind >> std::hex);
        ASSERT_EQ(kind, 'P');
        for (auto& word : words)
            ASSERT_TRUE(row >> word);
        ASSERT_LE(words[0], 255);
        ASSERT_LE(words[1], 1);
        ASSERT_LE(words[2], 1);
        ASSERT_LE(words[3], 1);
        ASSERT_LE(words[4], 1);
        ASSERT_LE(words[5], 2);
        std::vector<uint32_t> expected(words[5]), queries;
        for (auto& query : expected) {
            ASSERT_TRUE(row >> query);
            ASSERT_LE(query, 1);
        }
        std::string extra;
        ASSERT_FALSE(row >> extra);
        const bool allowed = GroundJumpAllowed(
            words[0], words[1],
            [&] {
                queries.push_back(0);
                return words[2] != 0;
            },
            [&] {
                queries.push_back(1);
                return words[3] != 0;
            });
        EXPECT_EQ(allowed, bool(words[4])) << "BDS jump permission case " << cases;
        EXPECT_EQ(queries, expected) << "BDS jump permission case " << cases;
        ++cases;
    }
    EXPECT_TRUE(input.eof());
    EXPECT_EQ(cases, 2048);
}
