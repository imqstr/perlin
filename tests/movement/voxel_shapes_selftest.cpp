#include "world/movement/VoxelShapes.hpp"

#include <algorithm>
#include <gtest/gtest.h>

TEST(VoxelShapes, DisjointCellsBecomeBoxes) {
    perlin::proto::VoxelShape shape;
    shape.cells.xSize = 32;
    shape.cells.ySize = shape.cells.zSize = 1;
    shape.cells.storage = {0x55, 0x55, 0x55, 0x55};
    for (int x = 0; x <= 32; ++x)
        shape.xCoordinates.push_back(static_cast<float>(x) / 32.0f);
    shape.yCoordinates = shape.zCoordinates = {0, 1};
    perlin::proto::VoxelShapesPacket packet;
    packet.shapes.push_back(shape);
    packet.nameMap.push_back({"test:disjoint", 0});
    auto& registry = perlin::VoxelShapeRegistry::Instance();
    const auto before = registry.Revision();
    registry.Set(packet);
    EXPECT_NE(registry.Revision(), before);
    std::vector<perlin::physics::Box> boxes;
    EXPECT_TRUE(registry.Find("test:disjoint", boxes));
    EXPECT_EQ(boxes.size(), 16);
    for (int x = 0; x < 32; ++x) {
        const double center = (x + 0.5) / 32.0;
        const bool contained = std::ranges::any_of(boxes, [&](const auto& box) {
            return box.x0 < center && box.x1 > center && box.y0 < 0.5 && box.y1 > 0.5 && box.z0 < 0.5 &&
                   box.z1 > 0.5;
        });
        EXPECT_EQ(contained, x % 2 == 0) << "cell " << x;
    }
    const auto setRevision = registry.Revision();
    registry.Clear();
    EXPECT_NE(registry.Revision(), setRevision);
}
