#include "world/movement/Sneak.hpp"
#include "../../support/TestData.hpp"
#include <gtest/gtest.h>
#include <bit>
#include <fstream>
#include <sstream>
#include <string>
using namespace perlin::physics::bds;
TEST(BedrockSneak, StopsAtTheSameEdges) {
    std::ifstream input(perlin::test::testData("movement/data/bds_sneak.txt"));
    ASSERT_TRUE(input);
    std::string line;
    int cases = 0;
    while (std::getline(input, line)) {
        if (line.empty() || line[0] == '#')
            continue;
        std::istringstream row(line);
        char kind;
        ASSERT_TRUE(row >> kind >> std::hex);
        ASSERT_EQ(kind, 'S');
        std::array<uint32_t, 19> w{};
        for (auto& v : w)
            ASSERT_TRUE(row >> v);
        ASSERT_LE(w[0], 255);
        ASSERT_LE(w[1], 2);
        ASSERT_LE(w[2], 2);
        ASSERT_LE(w[3], 1);
        ASSERT_LE(w[4], 1);
        ASSERT_LE(w[18], 32);
        std::vector<CollisionBox> shapes(w[18]);
        for (auto& box : shapes)
            for (float& v : box) {
                uint32_t bits;
                ASSERT_TRUE(row >> bits);
                v = std::bit_cast<float>(bits);
            }
        std::array<uint32_t, 7> out{};
        for (auto& v : out)
            ASSERT_TRUE(row >> v);
        std::string extra;
        ASSERT_FALSE(row >> extra);
        auto f = [&](int i) {
            return std::bit_cast<float>(w[i]);
        };
        CollisionBox body{f(6), f(7), f(8), f(9), f(10), f(11)};
        SneakMovement result{{f(12), f(13), f(14)}, {f(15), f(16), f(17)}};
        std::optional<bool> control;
        if (w[1] == 1)
            control = w[3] != 0;
        bool requestFlag = w[4] != 0;
        if (ShouldClipSneak(static_cast<uint8_t>(w[0]), control, w[2] == 1, requestFlag))
            result = ClipSneakMovement(body, f(5), result.movement, result.velocity, shapes);
        SCOPED_TRACE(testing::Message() << "Sneak case " << cases);
        EXPECT_EQ(bool(out[0]), requestFlag);
        for (int i = 0; i < 3; ++i) {
            EXPECT_EQ(std::bit_cast<uint32_t>(result.movement[i]), out[i + 1]);
            EXPECT_EQ(std::bit_cast<uint32_t>(result.velocity[i]), out[i + 4]);
        }

        ++cases;
    }
    EXPECT_TRUE(input.eof());
    EXPECT_EQ(cases, 1024);
}
