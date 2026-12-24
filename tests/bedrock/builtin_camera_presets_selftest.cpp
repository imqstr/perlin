#include "client/systems/camera/BuiltinCameraPresets.hpp"

#include <gtest/gtest.h>

TEST(BuiltinCameraPresets, HaveTheVanillaOrder) {
    const auto& p = perlin::camera::kBuiltinPresets;
    ASSERT_EQ(p.size(), 4);
    EXPECT_EQ(p[0], "minecraft:first_person");
    EXPECT_EQ(p[1], "minecraft:third_person");
    EXPECT_EQ(p[2], "minecraft:third_person_front");
    EXPECT_EQ(p[3], "minecraft:free");
}
