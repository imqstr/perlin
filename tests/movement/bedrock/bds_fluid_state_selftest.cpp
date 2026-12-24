#include "world/movement/FluidState.hpp"
#include "world/movement/EntityMembership.hpp"
#include "../../support/TestData.hpp"

#include <gmock/gmock.h>
#include <gtest/gtest.h>
#include <algorithm>
#include <array>
#include <bit>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

using namespace perlin::physics::bds;

namespace {
    struct Pool {
        std::vector<uint32_t> values;
        std::vector<std::span<const uint32_t>> pages;

        Pool(uint32_t entity, uint32_t membership) {
            const auto page = (entity & 0x3FFFF) >> 11;
            pages.resize(page + (membership != 3));
            if (membership == 3 || membership == 4)
                return;
            values.resize(2048, 0xFFFFFFFF);
            uint32_t value = (entity & 0xFFFC0000) | 17;
            if (membership == 0)
                value = 0xFFFFFFFF;
            if (membership == 2)
                value ^= 0x40000;
            if (membership == 5)
                value = (entity & 0xFFFC0000) | 0x3FFFF;
            values[entity & 0x7FF] = value;
            pages[page] = values;
        }
        bool Contains(uint32_t entity) const {
            return EntityMembership{pages}.Contains(entity);
        }
    };
}

TEST(BedrockFluidState, MatchesTheServer) {
    std::ifstream input(perlin::test::testData("movement/data/bds_fluid_state.txt"));
    ASSERT_TRUE(input);
    std::string line;
    int waterCases = 0, lavaCases = 0, chainedCases = 0, materialCases = 0, boundsCases = 0;
    std::array<uint32_t, 4> previousChain{};
    uint32_t chainEntity = 0;
    while (std::getline(input, line)) {
        if (line.empty() || line[0] == '#')
            continue;
        std::istringstream row(line);
        char kind;
        ASSERT_TRUE(row >> kind >> std::hex);
        if (kind == 'W' || kind == 'C') {
            std::array<uint32_t, 18> words;
            for (auto& word : words)
                ASSERT_TRUE(row >> word);
            for (int i = 2; i <= 4; ++i)
                ASSERT_LE(words[i], 5);
            ASSERT_LE(words[5], 1);
            ASSERT_LE(words[6], 1);
            ASSERT_LE(words[8], 1);
            if (kind == 'C') {
                uint32_t chain, tick;
                ASSERT_TRUE(row >> chain >> tick);
                ASSERT_EQ(chain, uint32_t(chainedCases / 16));
                ASSERT_EQ(tick, uint32_t(chainedCases % 16));
                const std::array current{words[4], words[7], words[8], words[9]};
                ASSERT_FALSE(tick && (current != previousChain || words[0] != chainEntity));
                chainEntity = words[0];
                ++chainedCases;
            }
            Pool falling(words[0], words[2]), passenger(words[0], words[3]), water(words[0], words[4]);
            bool wasInWater = water.Contains(words[0]);
            const bool previous = wasInWater;
            float fall = std::bit_cast<float>(words[7]);
            std::optional<uint32_t> splash;
            if (words[8])
                splash = words[9];
            uint32_t boatQueries = 0;
            UpdateWaterState(
                words[1], wasInWater, fall, splash,
                [&] {
                    if (!passenger.Contains(words[0]) || !words[5])
                        return false;
                    ++boatQueries;
                    return words[6] != 0;
                },
                [&] {
                    return falling.Contains(words[0]);
                });
            const std::array<uint32_t, 8> actual{uint32_t(wasInWater),
                                                 std::bit_cast<uint32_t>(fall),
                                                 uint32_t(splash.has_value()),
                                                 splash.value_or(words[9]),
                                                 uint32_t(!previous && wasInWater),
                                                 uint32_t(previous && !wasInWater),
                                                 boatQueries,
                                                 uint32_t(!previous && wasInWater)};
            EXPECT_THAT(std::span(words).subspan<10>(), testing::ElementsAreArray(actual))
                << "BDS water-state case " << waterCases;
            previousChain = {actual[0], actual[1], actual[2], actual[3]};
            if (kind == 'W')
                ++waterCases;
        } else if (kind == 'L') {
            std::array<uint32_t, 6> words;
            for (auto& word : words)
                ASSERT_TRUE(row >> word);
            ASSERT_LE(words[2], 5);
            const bool previous = Pool(words[0], words[2]).Contains(words[0]);
            const bool lava = WasInLava(words[1]);
            const std::array<uint32_t, 3> actual{uint32_t(lava), uint32_t(!previous && lava),
                                                 uint32_t(previous && !lava)};
            EXPECT_THAT(std::span(words).subspan<3>(), testing::ElementsAreArray(actual))
                << "BDS lava-state case " << lavaCases;
            ++lavaCases;
        } else if (kind == 'K') {
            std::array<uint32_t, 4> words;
            for (auto& word : words)
                ASSERT_TRUE(row >> word);
            ASSERT_LE(words[0], 1);
            ASSERT_LE(words[1], 1);
            EXPECT_EQ(SelectFluidMaterial(words[0], words[1]), words[2]);
            EXPECT_EQ(words[0], words[3]);
            ++materialCases;
        } else if (kind == 'B') {
            std::array<uint32_t, 25> words;
            for (auto& word : words)
                ASSERT_TRUE(row >> word);
            ASSERT_LE(words[6], 1);
            CollisionBox box;
            for (int i = 0; i < 6; ++i)
                box[i] = std::bit_cast<float>(words[i]);
            const auto bounds = MakeLiquidQueryBounds(box, words[6]);
            std::array<uint32_t, 18> actual;
            int index = 0;
            for (const auto& output : {bounds.lava, bounds.water, bounds.readiness})
                for (auto value : output)
                    actual[index++] = std::bit_cast<uint32_t>(value);
            EXPECT_THAT(std::span(words).subspan<7>(), testing::ElementsAreArray(actual))
                << "BDS liquid bounds case " << boundsCases;
            ++boundsCases;
        } else
            FAIL();
        std::string extra;
        ASSERT_FALSE(row >> extra);
    }
    EXPECT_TRUE(input.eof());
    EXPECT_EQ(waterCases, 2048);
    EXPECT_EQ(lavaCases, 128);
    EXPECT_EQ(chainedCases, 512);
    EXPECT_EQ(materialCases, 32);
    EXPECT_EQ(boundsCases, 1024);
}
