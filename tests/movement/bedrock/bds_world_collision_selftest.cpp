#include "world/movement/WorldCollision.hpp"
#include "../../support/TestData.hpp"

#include <gtest/gtest.h>
#include <bit>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

using namespace perlin::physics::bds;

TEST(BedrockUnavailableChunks, BlockTheSameCells) {
    std::ifstream input(perlin::test::testData("movement/data/bds_unavailable_chunks.txt"));
    ASSERT_TRUE(input);
    int cases = 0;
    std::string line;
    while (std::getline(input, line)) {
        if (line.empty() || line[0] == '#')
            continue;
        std::istringstream row(line);
        char kind;
        uint32_t mode;
        ASSERT_TRUE(row >> kind >> std::hex >> mode);
        ASSERT_EQ(kind, 'U');
        ASSERT_LE(mode, 6);
        CollisionBox bounds;
        for (auto& value : bounds) {
            uint32_t word;
            ASSERT_TRUE(row >> word);
            value = std::bit_cast<float>(word);
        }
        uint32_t count;
        ASSERT_TRUE(row >> count);
        ASSERT_LE(count, 512);
        std::vector<std::array<uint32_t, 2>> expectedVisits(count), visited;
        for (auto& pair : expectedVisits)
            ASSERT_TRUE(row >> pair[0] >> pair[1]);
        ASSERT_TRUE(row >> count);
        ASSERT_LE(count, 512);
        std::vector<std::array<uint32_t, 7>> expectedBarriers(count), barriers;
        for (auto& box : expectedBarriers)
            for (auto& word : box)
                ASSERT_TRUE(row >> word);
        std::string extra;
        ASSERT_FALSE(row >> extra);
        CollectUnavailableChunkBarriers(
            bounds,
            [&](int32_t x, int32_t z) {
                visited.push_back({std::bit_cast<uint32_t>(x), std::bit_cast<uint32_t>(z)});
                uint32_t state =
                    mode == 6 ? (static_cast<uint32_t>(x) + 2 * static_cast<uint32_t>(z)) & 7 : mode;
                if (state == 2)
                    state = (static_cast<uint32_t>(x) + static_cast<uint32_t>(z)) & 1 ? 1 : 0;
                return ChunkCollisionState{state != 1, state == 3 ? 0x8000000080000000ULL : 0,
                                           static_cast<uint8_t>(state == 4),
                                           static_cast<uint8_t>(state == 5)};
            },
            [&](const CollisionBox& box) {
                std::array<uint32_t, 7> words{};
                for (int i = 0; i < 6; ++i)
                    words[i] = std::bit_cast<uint32_t>(box[i]);
                words[6] = 1;
                barriers.push_back(words);
            });
        EXPECT_EQ(visited, expectedVisits) << "Unavailable-chunk case " << cases;
        EXPECT_EQ(barriers, expectedBarriers) << "Unavailable-chunk case " << cases;
        ++cases;
    }
    EXPECT_TRUE(input.eof());
    EXPECT_EQ(cases, 564);
}
