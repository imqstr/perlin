#include "../physics/Walker.hpp"
#include "world/movement/PlayerPhysics.hpp"
#include "../../support/TestData.hpp"

#include <gtest/gtest.h>
#include <array>
#include <bit>
#include <cstdint>
#include <fstream>
#include <sstream>
#include <string>

using namespace perlin::physics;
using walk::Controls;
using walk::Step;
using walk::Traits;
using walk::Walker;

namespace {
    struct EmptyWorld : World {
        BlockShape Query(int, int, int) const override {
            return {};
        }
    };
}

TEST(BedrockGlidingTrace, MatchesTheServerTickByTick) {
    std::ifstream input(perlin::test::testData("movement/data/bds_gliding_sequence.txt"));
    ASSERT_TRUE(input);
    EmptyWorld world;
    Walker state;
    float referenceGlideFall = 0, expectedIntegratedFall = 0;
    int scenarios = 0, ticks = 0;
    std::string line;
    while (std::getline(input, line)) {
        if (line.empty() || line[0] == '#')
            continue;
        std::istringstream row(line);
        char kind;
        row >> kind >> std::hex;
        const int fields = kind == 'B' ? 7 : kind == 'C' ? 15 : 0;
        ASSERT_TRUE(fields);
        std::array<uint32_t, 15> words{};
        for (int i = 0; i < fields; ++i)
            ASSERT_TRUE(row >> words[i]);
        std::string extra;
        ASSERT_FALSE(row >> extra);
        const auto f = [&](int index) {
            return std::bit_cast<float>(words[index]);
        };
        if (kind == 'B') {
            ASSERT_EQ(words[0], static_cast<uint32_t>(scenarios));
            ASSERT_EQ(ticks, scenarios * 96);
            state = {};
            state.y = 1000;
            state.vx = f(1);
            state.vy = f(2);
            state.vz = f(3);
            state.fallDistance = f(4);
            referenceGlideFall = expectedIntegratedFall = f(4);
            state.previousRotation = {f(5), f(6)};
            ++scenarios;
            continue;
        }
        ASSERT_TRUE(scenarios);
        const auto check = [&](uint32_t actual, int expected) {
            EXPECT_EQ(actual, words[expected]) << "Tick " << ticks << ", field " << expected;
        };
        Controls controls;
        controls.gliding = true;
        controls.pitch = f(1);
        state.yaw = f(2);
        if (words[3])
            controls.movementEffects.push_back(
                {uint64_t(words[5]) | (uint64_t(words[6]) << 32), std::bit_cast<int32_t>(words[4]), 0});
        Traits attributes;
        attributes.slowFalling = words[0] != 0;
        if (static_cast<float>(state.vy) > -0.5f)
            referenceGlideFall = expectedIntegratedFall = 1.0f;
        check(std::bit_cast<uint32_t>(referenceGlideFall), 10);
        expectedIntegratedFall = f(8) < 0 ? expectedIntegratedFall - f(8) : 0.0f;
        Step(state, controls, attributes, world);
        check(std::bit_cast<uint32_t>(static_cast<float>(state.vx)), 7);
        check(std::bit_cast<uint32_t>(static_cast<float>(state.vy)), 8);
        check(std::bit_cast<uint32_t>(static_cast<float>(state.vz)), 9);
        EXPECT_EQ(std::bit_cast<uint32_t>(state.fallDistance),
                  std::bit_cast<uint32_t>(expectedIntegratedFall))
            << "Tick " << ticks << ": integrated fall-distance mismatch";
        const auto& effect = state.movementEffects[0];
        check(static_cast<uint32_t>(effect.tick), 11);
        check(static_cast<uint32_t>(effect.tick >> 32), 12);
        check(std::bit_cast<uint32_t>(effect.remaining), 13);
        check(std::bit_cast<uint32_t>(effect.type), 14);
        ++ticks;
    }
    EXPECT_TRUE(input.eof());
    EXPECT_EQ(scenarios, 3);
    EXPECT_EQ(ticks, 288);
}
