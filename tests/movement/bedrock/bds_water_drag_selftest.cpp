#include "world/movement/WaterDrag.hpp"
#include "../../support/TestData.hpp"

#include <gtest/gtest.h>
#include <array>
#include <bit>
#include <cstdint>
#include <fstream>
#include <sstream>
#include <string>

using namespace perlin::physics::bds;

TEST(BedrockWater, DragAndAccelerationMatchTheServer) {
    int cases = 0, dragCases = 0, accelerationCases = 0;
    for (const std::string_view fixture : {"bds_water_drag.txt", "bds_water_acceleration.txt"}) {
        std::ifstream input(perlin::test::testData("movement/data/" + std::string(fixture)));
        ASSERT_TRUE(input);
        std::string line;
        while (std::getline(input, line)) {
            if (line.empty() || line[0] == '#')
                continue;
            std::istringstream row(line);
            char kind;
            row >> kind >> std::hex;
            ASSERT_EQ(kind, (fixture == "bds_water_drag.txt" ? 'W' : 'A'));
            std::array<uint32_t, 12> words{};
            const int fields = kind == 'W' ? 12 : 10;
            for (int i = 0; i < fields; ++i)
                ASSERT_TRUE(row >> words[i]);
            std::string extra;
            ASSERT_FALSE(row >> extra);
            const auto f = [&](int i) {
                return std::bit_cast<float>(words[i]);
            };
            if (kind == 'A') {
                const auto result = WaterAcceleration(
                    words[0] & 1 ? std::optional<float>(f(6)) : std::nullopt,
                    words[0] & 2 ? std::optional<float>(f(7)) : std::nullopt, f(8), f(4),
                    std::bit_cast<int32_t>(words[5]), words[2] != 0, words[3] != 0, words[1] == 2);
                const auto got = std::bit_cast<uint32_t>(result);
                EXPECT_EQ(got, words[9]) << "Acceleration case " << accelerationCases;
                ++accelerationCases;
            } else {
                const auto result = WaterDrag({f(6), f(7), f(8)}, words[0] != 0, words[1] != 0, f(4),
                                              std::bit_cast<int32_t>(words[5]),
                                              words[2] ? std::optional<float>(f(3)) : std::nullopt);
                const std::array<float, 3> actual{result.x, result.y, result.z};
                for (int axis = 0; axis < 3; ++axis) {
                    const auto got = std::bit_cast<uint32_t>(actual[axis]);
                    EXPECT_EQ(got, words[axis + 9]) << "Case " << cases << ", axis " << axis;
                }
                ++dragCases;
            }
            ++cases;
        }
        ASSERT_TRUE(input.eof());
    }
    EXPECT_EQ(dragCases, 4320);
    EXPECT_EQ(accelerationCases, 6912);
}
