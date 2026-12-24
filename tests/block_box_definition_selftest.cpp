#include "client/systems/resources/BlockBoxDefinition.hpp"

#include <gtest/gtest.h>

using namespace perlin;

namespace {
    CollisionSet Parse(const char* text) {
        json::Value json;
        std::string error;
        EXPECT_TRUE(json::Value::Parse(text, json, error)) << "bad fixture";
        return ParseBlockBoxComponent(&json);
    }
}
TEST(BlockBoxDefinition, NetworkAndPackEncodingsAgree) {
    const auto pad =
        Parse(R"({"enabled":1,"boxes":[{"minX":1,"minY":0,"minZ":1,"maxX":15,"maxY":1,"maxZ":15}]})");
    EXPECT_TRUE(pad.defined) << "network lily pad shape missing";
    ASSERT_EQ(pad.boxes.size(), 1);
    EXPECT_EQ(pad.boxes[0], (CollisionBox{0.0625f, 0, 0.0625f, 0.9375f, 0.0625f, 0.9375f}))
        << "network corners treated as origin/size";
    const auto authored = Parse(R"({"origin":[-7,0,-7],"size":[14,1,14]})");
    EXPECT_EQ(authored.boxes, pad.boxes) << "pack and network encodings disagree";
    const auto dropper = Parse(
        R"({"boxes":[{"minX":0,"minY":0,"minZ":0,"maxX":16,"maxY":4,"maxZ":16},{"minX":4,"minY":4,"minZ":4,"maxX":12,"maxY":12,"maxZ":12}]})");
    ASSERT_EQ(dropper.boxes.size(), 2) << "multi-box item dropper collapsed to a cube";
    EXPECT_EQ(dropper.boxes[1][4], 0.75f);
}

TEST(BlockBoxDefinition, RejectsBrokenBoxes) {
    const auto disabled = Parse(R"({"enabled":0,"boxes":[{"origin":[-8,0,-8],"size":[16,16,16]}]})");
    EXPECT_TRUE(disabled.defined) << "disabled component still has a box";
    EXPECT_TRUE(disabled.boxes.empty());
    EXPECT_TRUE(Parse(R"({"boxes":[{"minX":0,"maxX":16}]})").boxes.empty())
        << "malformed network box became full cube";
    EXPECT_TRUE(Parse(R"({"origin":[-8,0,-8],"size":[16,0,16]})").boxes.empty())
        << "zero-height box has collision";
    EXPECT_TRUE(Parse(R"({"boxes":[{"minY":0,"maxY":16}]})").boxes.empty())
        << "partial corners became full cube";
    EXPECT_TRUE(Parse(R"({"origin":[1e100,0,0]})").boxes.empty()) << "unrepresentable origin admitted";
    EXPECT_TRUE(Parse(R"({"origin":[3e38,0,0],"size":[3e38,16,16]})").boxes.empty())
        << "overflowing box admitted";
    EXPECT_TRUE(Parse(R"({"boxes":false})").boxes.empty()) << "malformed box collection became full cube";
    EXPECT_FALSE(ParseBlockBoxComponent(nullptr).defined) << "missing component overrides vanilla";
}

TEST(BlockBoxDefinition, RotatesWithTheBlock) {
    const auto lattice = Parse(R"({"origin":[-8,0,-8],"size":[16,10,2]})");
    const auto latticeCollision =
        Parse(R"({"boxes":[{"minX":0,"minY":0,"minZ":0,"maxX":16,"maxY":10,"maxZ":2}]})");
    ASSERT_EQ(lattice.boxes.size(), 1) << "lattice collision and selection encodings disagree";
    EXPECT_EQ(latticeCollision.boxes, lattice.boxes);
    constexpr CollisionBox expected[] = {
        {0, 0, 0, 1, 0.625f, 0.125f},
        {0, 0, 0, 0.125f, 0.625f, 1},
        {0, 0, 0.875f, 1, 0.625f, 1},
        {0.875f, 0, 0, 1, 0.625f, 1},
    };
    for (int turns = 0; turns < 4; ++turns) {
        json::Value wire;
        std::string error;
        EXPECT_TRUE(json::Value::Parse("{\"RY\":" + std::to_string(turns) + "}", wire, error))
            << "bad rotation fixture";
        const auto transform = ParseBlockTransform(&wire);
        ASSERT_TRUE(transform) << "network rotation left the lattice on the wrong side";
        EXPECT_EQ(TransformBlockBox(lattice.boxes.front(), *transform), expected[turns]);
    }
}

TEST(BlockBoxDefinition, TransformsWithTheModel) {
    const auto lattice = Parse(R"({"origin":[-8,0,-8],"size":[16,10,2]})");
    json::Value authoredTransform;
    std::string error;
    EXPECT_TRUE(json::Value::Parse(R"({"rotation":[0,90,0],"scale":[1,1,0.5],"translation":[1,0,0]})",
                                   authoredTransform, error))
        << "bad authored transformation fixture";
    const auto transform = ParseBlockTransform(&authoredTransform);
    ASSERT_TRUE(transform) << "authored box did not scale, rotate and translate with the model";
    EXPECT_EQ(TransformBlockBox(lattice.boxes.front(), *transform),
              (CollisionBox{0.3125f, 0, 0, 0.375f, 0.625f, 1}));
}
