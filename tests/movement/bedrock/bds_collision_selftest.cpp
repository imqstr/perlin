#include "world/movement/Collision.hpp"
#include "../../support/TestData.hpp"

#include <gtest/gtest.h>
#include <bit>
#include <cstdint>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

using namespace perlin::physics::bds;

TEST(BedrockCollision, MatchesTheServer) {
    int contactCases = 0, moveCases = 0, recoveryCases = 0, updateCases = 0, stepCases = 0, broadCases = 0,
        filterCases = 0;
    for (const std::string_view file : {"bds_collision.txt", "bds_step.txt", "bds_broadphase.txt"}) {
        std::ifstream input(perlin::test::testData("movement/data/" + std::string(file)));
        ASSERT_TRUE(input);
        std::string line;
        while (std::getline(input, line)) {
            if (line.empty() || line[0] == '#')
                continue;
            std::istringstream stream(line);
            char kind;
            stream >> kind >> std::hex;
            std::vector<uint32_t> words;
            uint32_t word;
            while (stream >> word)
                words.push_back(word);
            ASSERT_TRUE(stream.eof());
            const auto f = [&](size_t index) {
                return std::bit_cast<float>(words.at(index));
            };
            const auto box = [&](size_t index) -> CollisionBox {
                return {f(index), f(index + 1), f(index + 2), f(index + 3), f(index + 4), f(index + 5)};
            };
            const auto vector = [&](size_t index) -> CollisionVector {
                return {f(index), f(index + 1), f(index + 2)};
            };
            const auto check = [&](float actual, size_t expected) {
                EXPECT_EQ(std::bit_cast<uint32_t>(actual), words.at(expected))
                    << kind << " case " << contactCases << "/" << moveCases << " step " << stepCases
                    << " field " << expected << ": " << std::bit_cast<uint32_t>(actual) << " != BDS "
                    << words[expected];
            };
            if (kind == 'C') {
                ASSERT_EQ(words.size(), 23);
                const auto result = Collide(box(0), box(6), vector(12));
                check(result.penetration, 15);
                for (size_t axis = 0; axis < 3; ++axis) {
                    check(result.clipped[axis], 16 + axis);
                    check(result.recovered[axis], 19 + axis);
                }
                EXPECT_EQ(static_cast<uint32_t>(result.axis), words[22]);
                ++contactCases;
            } else if (kind == 'M') {
                ASSERT_GE(words.size(), 21);
                ASSERT_LE(words[0], 3);
                ASSERT_LE(words[1], 6);
                const size_t end = 11 + words[0] * 3 + words[1] * 6;
                ASSERT_EQ(words.size(), end + 10);
                std::vector<CollisionVector> moves;
                std::vector<CollisionBox> colliders;
                size_t cursor = 11;
                for (uint32_t i = 0; i < words[0]; ++i, cursor += 3)
                    moves.push_back(vector(cursor));
                for (uint32_t i = 0; i < words[1]; ++i, cursor += 6)
                    colliders.push_back(box(cursor));
                const auto result = ResolveMoves(box(2), moves, colliders, vector(8));
                for (size_t axis = 0; axis < 3; ++axis)
                    check(result.displacement[axis], end + axis);
                check(result.penetration, end + 3);
                for (size_t axis = 0; axis < 6; ++axis)
                    check(result.box[axis], end + 4 + axis);
                ++moveCases;
            } else if (kind == 'R') {
                ASSERT_EQ(words.size(), 12);
                RecoveryState state;
                state.flags = words[0];
                state.hasHistory = words[1] != 0;
                state.minimum = vector(2);
                if (words[5] != 0)
                    state.customMinimum = vector(6);
                const auto result = RecoveryLimits(state);
                for (size_t axis = 0; axis < 3; ++axis)
                    check(result[axis], 9 + axis);
                ++recoveryCases;
            } else if (kind == 'U') {
                ASSERT_EQ(words.size(), 5);
                RecoveryState state;
                state.flags = words[0];
                state.customMinimum = CollisionVector{1, 2, 3};
                UpdateRecovery(state, words[1] != 0, words[2] != 0);
                EXPECT_EQ(state.flags, words[3]);
                EXPECT_EQ(state.customMinimum.has_value(), (words[4] != 0));
                ++updateCases;
            } else if (kind == 'T') {
                ASSERT_EQ(words.size(), 12);
                bool oneShot = words[9] != 0;
                const bool selected =
                    ShouldAutoStep(f(0), vector(1), vector(4), words[7] != 0, words[8] != 0, oneShot);
                EXPECT_EQ(selected, (words[10] != 0));
                EXPECT_EQ(oneShot, (words[11] != 0));
                ++filterCases;
            } else if (kind == 'B') {
                ASSERT_EQ(words.size(), 19);
                const auto result = SearchMovement(box(1), vector(7), f(0));
                for (size_t axis = 0; axis < 3; ++axis)
                    check(result.movement[axis], 10 + axis);
                for (size_t index = 0; index < 6; ++index)
                    check(result.region[index], 13 + index);
                ++broadCases;
            } else if (kind == 'S') {
                ASSERT_GE(words.size(), 23);
                ASSERT_LE(words[1], 8);
                ASSERT_EQ(words.size(), 23 + words[1] * 6);
                const auto start = box(2);
                const auto velocity = vector(8);
                const auto limits = vector(11);
                std::vector<CollisionBox> shapes;
                for (size_t index = 0; index < words[1]; ++index)
                    shapes.push_back(box(14 + index * 6));
                const std::array<CollisionVector, 3> moves{
                    {{0, velocity[1], 0}, {velocity[0], 0, 0}, {0, 0, velocity[2]}}};
                auto result = ResolveMoves(start, moves, shapes, limits);
                TryAutoStep(start, velocity, f(0), shapes, limits, result);
                const size_t end = 14 + shapes.size() * 6;
                for (size_t axis = 0; axis < 3; ++axis)
                    check(result.displacement[axis], end + axis);
                for (size_t index = 0; index < 6; ++index)
                    check(result.box[index], end + 3 + index);
                ++stepCases;
            } else {
                FAIL();
            }
        }
        ASSERT_TRUE(input.eof());
    }

    EXPECT_EQ(contactCases, 2404);
    EXPECT_EQ(moveCases, 512);
    EXPECT_EQ(recoveryCases, 384);
    EXPECT_EQ(updateCases, 128);
    EXPECT_EQ(stepCases, 512);
    EXPECT_EQ(broadCases, 512);
    EXPECT_EQ(filterCases, 256);
}
