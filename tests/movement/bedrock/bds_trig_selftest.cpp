#include "world/movement/RelativeMovement.hpp"
#include "../../support/TestData.hpp"

#include <gtest/gtest.h>
#include <array>
#include <bit>
#include <cstdint>
#include <fstream>
#include <sstream>
#include <string>

using namespace perlin::physics::bds;

TEST(BedrockTrigonometry, MatchesTheServer) {
    int sineCases = 0, cosineCases = 0, movementCases = 0;
    for (const std::string_view fixture : {"bds_trig.txt", "bds_relative_movement.txt"}) {
        std::ifstream input(perlin::test::testData("movement/data/" + std::string(fixture)));
        ASSERT_TRUE(input);
        std::string line;
        while (std::getline(input, line)) {
            if (line.empty() || line[0] == '#')
                continue;
            std::istringstream row(line);
            char kind;
            row >> kind >> std::hex;
            const int count = fixture == "bds_trig.txt" ? (kind == 'S'   ? 3
                                                           : kind == 'C' ? 5
                                                                         : 0)
                                                        : (kind == 'M' ? 12 : 0);
            ASSERT_TRUE(count);
            std::array<uint32_t, 12> words{};
            for (int i = 0; i < count; ++i)
                ASSERT_TRUE(row >> words[i]);
            std::string extra;
            ASSERT_FALSE(row >> extra);
            const auto check = [&](float actual, int expected) {
                const auto got = std::bit_cast<uint32_t>(actual);
                EXPECT_EQ(got, words[expected])
                    << kind << " input " << (words[kind == 'M' ? 1 : 0]) << ", field " << expected;
            };
            const auto f = [&](int index) {
                return std::bit_cast<float>(words[index]);
            };
            const float angle = f(0);
            if (kind == 'S') {
                const float actual = Sine(angle);
                check(actual, 1);
                check(actual, 2);
                ++sineCases;
            } else if (kind == 'C') {
                const auto actual = SinCos(angle);
                check(actual.sine, 1);
                check(actual.cosine, 2);
                check(actual.sine, 3);
                check(actual.cosine, 4);
                ++cosineCases;
            } else {
                const auto actual = RelativeMovement({f(6), f(7), f(8)}, f(1), {f(2), f(3), f(4)}, f(5));
                check(actual.x, 9);
                check(actual.y, 10);
                check(actual.z, 11);
                ++movementCases;
            }
        }
        ASSERT_TRUE(input.eof());
    }
    EXPECT_EQ(sineCases, 3624);
    EXPECT_EQ(cosineCases, 3624);
    EXPECT_EQ(movementCases, 3584);
}
