#include "world/movement/Jump.hpp"
#include "../../support/TestData.hpp"
#include <gtest/gtest.h>
#include <fstream>
#include <sstream>
#include <string>
using namespace perlin::physics::bds;
TEST(BedrockJump, MatchesTheServer) {
    std::ifstream input(perlin::test::testData("movement/data/bds_jump.txt"));
    ASSERT_TRUE(input);
    int cases = 0;
    std::string line;
    while (std::getline(input, line)) {
        if (line.empty() || line[0] == '#')
            continue;
        std::istringstream row(line);
        char kind;
        ASSERT_TRUE(row >> kind >> std::hex);
        ASSERT_EQ(kind, 'J');
        std::array<uint64_t, 31> words{};
        for (auto& word : words)
            ASSERT_TRUE(row >> word);
        ASSERT_LE(words[0], 1);
        ASSERT_LE(words[1], 255);
        ASSERT_LE(words[2], 1);
        ASSERT_LE(words[3], 2);
        ASSERT_LE(words[5], 3);
        ASSERT_LE(words[7], 1);
        ASSERT_LE(words[18], 2);
        ASSERT_LE(words[26], 1);
        ASSERT_LE(words[30], 2);
        std::vector<BlockPosition> expected(words[30]), queries;
        for (auto& position : expected)
            for (auto& value : position) {
                uint32_t word;
                ASSERT_TRUE(row >> word);
                value = std::bit_cast<int32_t>(word);
            }
        std::string extra;
        ASSERT_FALSE(row >> extra);
        auto f = [&](int i) {
            return std::bit_cast<float>(static_cast<uint32_t>(words[i]));
        };
        JumpParameters parameters;
        parameters.alternate = words[0] != 0;
        parameters.sprinting = words[1] & 8;
        parameters.forceLowHeight = words[2] != 0;
        if (words[3] == 2)
            parameters.customHeight = f(4);
        if (words[5] == 1)
            parameters.effectAmplifier = std::bit_cast<int32_t>(static_cast<uint32_t>(words[6]));
        if (words[7])
            parameters.existingTrigger = TriggerJumpRequest{true, {-11, -12, -13}};
        parameters.bodyMinimumY = f(10);
        parameters.position = {f(11), f(12), f(13)};
        parameters.velocity = {f(14), f(15), f(16)};
        parameters.yaw = f(17);
        parameters.previousJumpPosition = {-9, -8, -7};
        if (words[18] == 1)
            parameters.syncedJumpLevel = std::bit_cast<int32_t>(static_cast<uint32_t>(words[19]));
        const auto result = GroundJump(parameters, [&](BlockPosition position) {
            queries.push_back(position);
            return words[queries.size() == 1 ? 8 : 9];
        });
        const std::array<float, 6> actual{result.previousJumpPosition.x,
                                          result.previousJumpPosition.y,
                                          result.previousJumpPosition.z,
                                          result.velocity.x,
                                          result.velocity.y,
                                          result.velocity.z};
        SCOPED_TRACE(testing::Message() << "BDS jump case " << cases);
        EXPECT_EQ(expected, queries);
        EXPECT_EQ(result.trigger.reducedSurface, bool(words[26]));
        for (int axis = 0; axis < 6; ++axis)
            EXPECT_EQ(std::bit_cast<uint32_t>(actual[axis]), words[axis + 20]);
        for (int axis = 0; axis < 3; ++axis)
            EXPECT_EQ(static_cast<uint32_t>(result.trigger.position[axis]), words[axis + 27]);

        ++cases;
    }
    EXPECT_TRUE(input.eof());
    EXPECT_EQ(cases, 1536);
}
