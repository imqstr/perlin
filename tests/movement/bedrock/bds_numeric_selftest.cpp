#include "world/movement/PhysicsNumerics.hpp"
#include "world/movement/SineTable.hpp"
#include "../../support/TestData.hpp"

#include <gtest/gtest.h>
#include <array>
#include <bit>
#include <cstdint>
#include <fstream>
#include <sstream>
#include <string>

using namespace perlin::physics::bds;

TEST(BedrockNumerics, MatchesTheServer) {
    std::ifstream input(perlin::test::testData("movement/data/bds_numeric.txt"));
    ASSERT_TRUE(input) << "Cannot read BDS fixture: "
                       << perlin::test::testData("movement/data/bds_numeric.txt");
    int cases = 0, intentCases = 0, frictionCases = 0, delayCases = 0, jumpCases = 0, accelerationCases = 0;
    std::string line;
    while (std::getline(input, line)) {
        if (line.empty() || line[0] == '#')
            continue;
        std::istringstream row(line);
        char kind;
        row >> kind >> std::hex;
        std::array<uint32_t, 11> words{};
        const int fields = kind == 'I'                    ? 11
                           : kind == 'F'                  ? 10
                           : kind == 'D'                  ? 2
                           : (kind == 'J' || kind == 'A') ? 7
                                                          : 0;
        ASSERT_TRUE(fields) << "Unknown fixture record: " << line;
        for (int i = 0; i < fields; ++i) {
            ASSERT_TRUE(row >> words[i]) << "Malformed fixture record: " << line;
        }
        std::string extra;
        ASSERT_FALSE(row >> extra) << "Unexpected trailing fixture field";
        const auto f = [&](int index) {
            return std::bit_cast<float>(words[index]);
        };
        const auto check = [&](float actual, int expected) {
            const uint32_t got = std::bit_cast<uint32_t>(actual);
            EXPECT_EQ(got, words[expected]) << "Case " << cases << " (" << kind << ") field " << expected;
        };
        if (kind == 'I') {
            const auto result = AttenuateTravelIntent({f(0), f(1), f(2)}, f(3));
            check(result.movement.x, 4);
            check(result.movement.y, 5);
            check(result.movement.z, 6);
            check(result.turn, 7);
            check(result.copiedMovement.x, 8);
            check(result.copiedMovement.y, 9);
            check(result.copiedMovement.z, 10);
            ++intentCases;
        } else if (kind == 'F') {
            const auto result = ApplyFriction({f(4), f(5), f(6)}, f(2), f(3), words[1] != 0, words[0] != 0);
            check(result.x, 7);
            check(result.y, 8);
            check(result.z, 9);
            ++frictionCases;
        } else if (kind == 'A') {
            float effectiveFriction = words[0] == 0 || words[1] == 1 ? f(3) : f(4);
            if (words[1] == 1 && words[2] == 0)
                effectiveFriction *= 1.225f;
            if (words[1] == 2)
                effectiveFriction = 0.0f;
            check(GroundAcceleration(f(5), effectiveFriction), 6);
            ++accelerationCases;
        } else if (kind == 'J') {
            const auto result = ApplySprintJump({f(1), 0.0f, f(2)}, f(0));
            EXPECT_EQ(JumpSinIndex(f(0)), words[3]);
            EXPECT_EQ(JumpCosIndex(f(0)), words[4]);
            check(result.x, 5);
            check(result.z, 6);
            ++jumpCases;
        } else {
            static_assert(sizeof(int) == sizeof(uint32_t));
            const auto actual = static_cast<uint32_t>(TickJumpDelay(std::bit_cast<int>(words[0])));
            EXPECT_EQ(actual, words[1]);
            ++delayCases;
        }
        ++cases;
    }
    EXPECT_TRUE(input.eof()) << "Incomplete fixture: intent=" << intentCases << " friction=" << frictionCases
                             << " delay=" << delayCases << " jump=" << jumpCases
                             << " acceleration=" << accelerationCases;
    EXPECT_EQ(intentCases, 109);
    EXPECT_EQ(frictionCases, 3052);
    EXPECT_EQ(delayCases, 8);
    EXPECT_EQ(jumpCases, 277);
    EXPECT_EQ(accelerationCases, 336);
    const int numericCases = cases;
    std::ifstream sine(perlin::test::testData("movement/data/bds_sine.bin"), std::ios::binary);
    for (const float actual : SineTable()) {
        std::array<unsigned char, 4> bytes{};
        ASSERT_TRUE(sine.read(reinterpret_cast<char*>(bytes.data()), bytes.size()))
            << "Missing or truncated BDS sine table";
        const uint32_t expected = uint32_t(bytes[0]) | (uint32_t(bytes[1]) << 8) |
                                  (uint32_t(bytes[2]) << 16) | (uint32_t(bytes[3]) << 24);
        EXPECT_EQ(std::bit_cast<uint32_t>(actual), expected) << "Sine entry " << cases - numericCases;
        ++cases;
    }
    char extra;
    EXPECT_FALSE(sine.get(extra)) << "Invalid BDS sine table length";
    EXPECT_TRUE(sine.eof());
}
