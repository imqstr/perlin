#include "world/movement/BambooShape.hpp"
#include "world/movement/PlayerPhysics.hpp"

#include <gtest/gtest.h>
#include <cmath>

using namespace perlin::physics;

TEST(BambooShape, CollisionAndModelShareTheOffset) {
    // The embedded Bedrock selection table records a stalk sampled at the origin.
    const auto origin = bds::GenerateBlockOffset(kBambooOffset, {0, 0, 0});
    EXPECT_NEAR(kBambooMin + origin.x, 0.3166666626930237, 1e-7)
        << "Bamboo offset differs from origin selection reference";
    EXPECT_NEAR(kBambooMin + origin.z, 0.38333332538604736, 1e-7);
    for (bool thick : {false, true}) {
        const double width = BambooWidth(thick);
        ASSERT_EQ(width, (thick ? 3.0 / 16.0 : 2.0 / 16.0));
        BlockShape shape;
        shape.randomOffset = kBambooOffset;
        shape.boxes.push_back({kBambooMin, 0, kBambooMin, kBambooMin + width, 1, kBambooMin + width});
        for (int x = -97; x <= 97; x += 3) {
            for (int z = -129; z <= 129; z += 5) {
                for (int y : {-64, 0, 64, 319}) {
                    const auto collisionOffset = shape.OffsetAt(x, y, z);
                    const auto modelOffset = BambooModelOffset({x, y, z}, thick);
                    const auto worldLocal =
                        shape.boxes.front().Offset(collisionOffset.x, collisionOffset.y, collisionOffset.z);
                    // Java's centered baked stalk is [7,9]/16 or [6.5,9.5]/16.
                    const double javaMin = 0.5 - width * 0.5;
                    const double javaMax = 0.5 + width * 0.5;
                    ASSERT_NEAR(worldLocal.x0, javaMin + modelOffset.x, 1e-7)
                        << "Bamboo shape mismatch at " << x << y << z << " (" << (thick ? "thick" : "thin")
                        << ")";
                    ASSERT_NEAR(worldLocal.z0, javaMin + modelOffset.z, 1e-7);
                    ASSERT_NEAR(worldLocal.x1, javaMax + modelOffset.x, 1e-7);
                    ASSERT_NEAR(worldLocal.z1, javaMax + modelOffset.z, 1e-7);
                    ASSERT_EQ(worldLocal.y0, 0);
                    ASSERT_EQ(worldLocal.y1, 1);
                    ASSERT_EQ(modelOffset.y, 0);
                    ASSERT_NEAR(collisionOffset.x, shape.OffsetAt(x, y + 1, z).x, 1e-7);
                    ASSERT_NEAR(collisionOffset.z, shape.OffsetAt(x, y + 1, z).z, 1e-7);
                }
            }
        }
    }
}
