#include "world/movement/Gliding.hpp"
#include "../../support/TestData.hpp"

#include <gtest/gtest.h>
#include <array>
#include <bit>
#include <cstdint>
#include <fstream>
#include <sstream>
#include <string>

using namespace perlin::physics::bds;

TEST(BedrockGliding, MatchesTheServer) {
    int rotations = 0, glides = 0, indices = 0;
    for (const std::string_view fixture : {"bds_rotation.txt", "bds_gliding.txt"}) {
        std::ifstream input(perlin::test::testData("movement/data/" + std::string(fixture)));
        ASSERT_TRUE(input);
        std::string line;
        while (std::getline(input, line)) {
            if (line.empty() || line[0] == '#')
                continue;
            std::istringstream row(line);
            char kind;
            row >> kind >> std::hex;
            ASSERT_TRUE(fixture == "bds_rotation.txt" ? kind == 'R' || kind == 'J' : kind == 'G');
            const int count = kind == 'R' ? 8 : kind == 'J' ? 5 : 14;
            std::array<uint32_t, 14> words{};
            for (int i = 0; i < count; ++i)
                ASSERT_TRUE(row >> words[i]);
            std::string extra;
            ASSERT_FALSE(row >> extra);
            const auto f = [&](int index) {
                return std::bit_cast<float>(words[index]);
            };
            const auto check = [&](float actual, int expected) {
                const auto got = std::bit_cast<uint32_t>(actual);
                EXPECT_EQ(got, words[expected])
                    << "Case " << rotations + glides << " (" << kind << "), field " << expected;
            };
            if (kind == 'R') {
                const auto result = DirectionFromRotation({f(0), f(1)}, {f(2), f(3)}, f(4));
                check(result.x, 5);
                check(result.y, 6);
                check(result.z, 7);
                ++rotations;
            } else if (kind == 'J') {
                EXPECT_EQ(JumpSinIndex(f(0)), words[1]);
                EXPECT_EQ(JumpCosIndex(f(0)), words[2]);
                const auto velocity = ApplySprintJump({0, 0, 0}, f(0));
                check(velocity.x, 3);
                check(velocity.z, 4);
                ++indices;
            } else {
                float fallDistance = f(9);
                const auto result = GlideVelocity({f(6), f(7), f(8)}, {f(4), f(5)}, {f(2), f(3)},
                                                  words[0] != 0, words[1] == 3, fallDistance);
                check(result.x, 10);
                check(result.y, 11);
                check(result.z, 12);
                check(fallDistance, 13);
                ++glides;
            }
        }
        ASSERT_TRUE(input.eof());
    }
    EXPECT_EQ(rotations, 836);
    EXPECT_EQ(glides, 704);
    EXPECT_EQ(indices, 10);
}
