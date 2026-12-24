#include "client/systems/resources/BlockOffsetDefinition.hpp"
#include "client/systems/resources/ServerBlocks.hpp"
#include "../support/TestData.hpp"

#include <gtest/gtest.h>
#include <bit>
#include <cmath>
#include <fstream>
#include <sstream>

using namespace perlin;

TEST(BlockOffsetDefinition, MatchesTheServerThroughTheRegistry) {
    std::ifstream input(perlin::test::testData("movement/data/bds_block_offset.txt"));
    ASSERT_TRUE(input);
    int cases = 0;
    auto& registry = ServerBlocks::Instance();
    const auto before = registry.CollisionRevision();
    registry.Reset();
    EXPECT_NE(registry.CollisionRevision(), before);
    std::string line;
    while (std::getline(input, line)) {
        if (!line.starts_with("O "))
            continue;
        std::istringstream row(line.substr(2));
        std::array<uint32_t, 15> words{};
        row >> std::hex;
        for (auto& word : words)
            ASSERT_TRUE(row >> word);
        json::Value definition = json::Value::MakeObject();
        constexpr const char* names[] = {"x", "y", "z"};
        bool representable = true;
        for (int axis = 0; axis < 3; ++axis) {
            const float low = std::bit_cast<float>(words[3 + axis * 3]);
            const float high = std::bit_cast<float>(words[4 + axis * 3]);
            const double descriptionLow = static_cast<double>(low) * 16.0;
            const double descriptionHigh = static_cast<double>(high) * 16.0;
            representable &= low <= high && std::abs(descriptionLow) <= std::numeric_limits<float>::max() &&
                             std::abs(descriptionHigh) <= std::numeric_limits<float>::max();
            auto range = json::Value::MakeObject();
            range.Set("min", json::Value(descriptionLow));
            range.Set("max", json::Value(descriptionHigh));
            auto value = json::Value::MakeObject();
            value.Set("range", std::move(range));
            value.Set("steps", json::Value(static_cast<double>(words[5 + axis * 3])));
            definition.Set(names[axis], std::move(value));
        }
        if (!representable)
            continue;
        CustomBlockCollision collision;
        collision.randomOffset = ParseBlockOffsetDefinition(&definition);
        ASSERT_TRUE(collision.randomOffset);
        const auto revision = registry.CollisionRevision();
        registry.SetCollision("test:random_offset", std::move(collision));
        CustomBlockCollision stored;
        ASSERT_NE(registry.CollisionRevision(), revision);
        ASSERT_TRUE(registry.Collision("test:random_offset", stored));
        ASSERT_TRUE(stored.randomOffset);
        const physics::bds::BlockPosition position{std::bit_cast<int32_t>(words[0]),
                                                   std::bit_cast<int32_t>(words[1]),
                                                   std::bit_cast<int32_t>(words[2])};
        const auto result = physics::bds::GenerateBlockOffset(*stored.randomOffset, position);
        ASSERT_EQ(std::bit_cast<uint32_t>(result.x), words[12]);
        ASSERT_EQ(std::bit_cast<uint32_t>(result.y), words[13]);
        ASSERT_EQ(std::bit_cast<uint32_t>(result.z), words[14]);
        ++cases;
    }
    EXPECT_TRUE(input.eof());
    EXPECT_EQ(cases, 959);
}

TEST(BlockOffsetDefinition, RejectsBadDefinitions) {
    for (const char* text : {"false", "{\"x\":3}", "{\"x\":{\"steps\":-1}}", "{\"x\":{\"steps\":0.5}}",
                             "{\"x\":{\"steps\":4294967296}}", "{\"z\":{\"range\":{\"min\":2,\"max\":1}}}",
                             "{\"x\":{\"range\":{\"min\":-1e99,\"max\":0}}}"}) {
        json::Value value;
        std::string error;
        ASSERT_TRUE(json::Value::Parse(text, value, error));
        ASSERT_FALSE(ParseBlockOffsetDefinition(&value));
    }
}

TEST(BlockOffsetDefinition, AcceptsAnEmptyDefinition) {
    json::Value defaults = json::Value::MakeObject();
    EXPECT_TRUE(ParseBlockOffsetDefinition(&defaults));
}

TEST(BlockOffsetDefinition, ResetRemovesTheCollision) {
    auto& registry = ServerBlocks::Instance();
    registry.SetCollision("test:random_offset", {});
    CustomBlockCollision removed;
    ASSERT_TRUE(registry.Collision("test:random_offset", removed));
    registry.Reset();
    EXPECT_FALSE(registry.Collision("test:random_offset", removed));
}
