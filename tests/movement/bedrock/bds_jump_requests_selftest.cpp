#include "world/movement/JumpRequests.hpp"
#include "../../support/TestData.hpp"

#include <gtest/gtest.h>
#include <array>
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
        EntityMembership View() const {
            return {pages};
        }
    };
}

TEST(BedrockJumpRequests, CreateTheSameComponents) {
    std::ifstream input(perlin::test::testData("movement/data/bds_jump_requests.txt"));
    ASSERT_TRUE(input);
    std::string line;
    int cases = 0;
    constexpr std::array routes{GroundJumpRequest::LocalPlayer, GroundJumpRequest::Other,
                                GroundJumpRequest::Squid, GroundJumpRequest::LavaSlime};
    while (std::getline(input, line)) {
        if (line.empty() || line[0] == '#')
            continue;
        std::istringstream row(line);
        char kind;
        std::array<uint32_t, 8> words;
        ASSERT_TRUE(row >> kind >> std::hex);
        ASSERT_EQ(kind, 'F');
        for (auto& word : words)
            ASSERT_TRUE(row >> word);
        std::string extra;
        ASSERT_FALSE(row >> extra);
        ASSERT_LT(words[5], routes.size());
        ASSERT_LE(words[6], 1);
        for (int index = 1; index <= 4; ++index)
            ASSERT_LE(words[index], 5);
        Pool local(words[0], words[1]), lava(words[0], words[2]), squid(words[0], words[3]),
            destination(words[0], words[4]);
        std::vector<GroundJumpRequest> queries;
        std::vector<std::pair<GroundJumpRequest, uint32_t>> creates;
        ClassifyGroundJump(
            words[0], local.View(), lava.View(), squid.View(),
            [&](GroundJumpRequest request) {
                queries.push_back(request);
                return destination.View();
            },
            [&](GroundJumpRequest request, uint32_t entity) {
                creates.emplace_back(request, entity);
            });
        SCOPED_TRACE(testing::Message() << "Case " << cases);
        EXPECT_EQ(queries, std::vector{routes[words[5]]});
        ASSERT_EQ(creates.size(), words[6]);
        if (creates.empty())
            EXPECT_EQ(words[7], 0);
        else
            EXPECT_EQ(creates.front(), (std::pair{routes[words[5]], words[7]}));
        ++cases;
    }
    EXPECT_TRUE(input.eof());
    EXPECT_EQ(cases, 1296);
}
