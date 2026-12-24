#include "network/Uuid.hpp"
#include <gtest/gtest.h>
#include <array>
#include <set>
#include <thread>
#include <vector>

TEST(BedrockIdentityUuid, FormatsVersion4) {
    using namespace perlin::net;
    std::array<uint8_t, 16> bytes{};
    bytes.fill(0xff);
    EXPECT_EQ(FormatUuidV4(bytes), "ffffffff-ffff-4fff-bfff-ffffffffffff");
    bytes.fill(0);
    EXPECT_EQ(FormatUuidV4(bytes), "00000000-0000-4000-8000-000000000000");
}

TEST(BedrockIdentityUuid, ParsesTheWireKey) {
    using namespace perlin::net;
    const auto id = ParseWireUuidKey("00112233445566778899aabbccddeeff");
    ASSERT_TRUE(id);
    EXPECT_EQ(id->bytes[0], 0);
    EXPECT_EQ(id->bytes[1], 0x11);
    EXPECT_EQ(id->bytes[15], 0xff);
    EXPECT_FALSE(ParseWireUuidKey("00112233445566778899aabbccddeefg"));
    EXPECT_FALSE(ParseWireUuidKey("00000000000000000000000000000000"));
    EXPECT_FALSE(ParseWireUuidKey("1234"));
}

TEST(BedrockIdentityUuid, RandomIdsAreUnique) {
    using namespace perlin::net;
    std::array<std::vector<Uuid>, 8> groups;
    std::vector<std::thread> threads;
    for (auto& group : groups)
        threads.emplace_back([&group] {
            for (int i = 0; i < 2048; ++i)
                group.push_back(RandomUuidV4());
        });
    for (auto& thread : threads)
        thread.join();
    std::set<std::array<uint8_t, 16>> seen;
    for (const auto& group : groups)
        for (const auto& uuid : group) {
            EXPECT_EQ((uuid.bytes[9] & 0xf0), 0x40);
            EXPECT_EQ((uuid.bytes[7] & 0xc0), 0x80);
            EXPECT_TRUE(seen.insert(uuid.bytes).second);
        }
}
