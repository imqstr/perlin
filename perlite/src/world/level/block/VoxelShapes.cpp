#include "world/level/block/VoxelShapes.hpp"

#include <set>

namespace perlin::server {
    VoxelShapes& VoxelShapes::Instance() {
        static VoxelShapes shapes;
        return shapes;
    }

    proto::VoxelShape VoxelShapes::ToCells(const std::vector<VoxelBox>& boxes) {
        proto::VoxelShape shape;
        if (boxes.empty()) {
            shape.xCoordinates = {0.0f};
            shape.yCoordinates = {0.0f};
            shape.zCoordinates = {0.0f};
            return shape;
        }
        std::vector<float> edges[3];
        for (size_t axis = 0; axis < 3; axis++) {
            std::set<float> set;
            for (const VoxelBox& b : boxes) {
                set.insert(b.min[axis]);
                set.insert(b.max[axis]);
            }
            edges[axis].assign(set.begin(), set.end());
        }
        const size_t nx = edges[0].size() - 1, ny = edges[1].size() - 1, nz = edges[2].size() - 1;
        const auto inside = [&](float x, float y, float z) {
            for (const VoxelBox& b : boxes)
                if (x >= b.min[0] && x <= b.max[0] && y >= b.min[1] && y <= b.max[1] && z >= b.min[2] &&
                    z <= b.max[2])
                    return true;
            return false;
        };
        shape.cells.xSize = static_cast<uint8_t>(nx);
        shape.cells.ySize = static_cast<uint8_t>(ny);
        shape.cells.zSize = static_cast<uint8_t>(nz);
        // One bit per cell, z varying fastest, then y, then x.
        shape.cells.storage.assign((nx * ny * nz + 7) / 8, 0);
        for (size_t x = 0; x < nx; x++)
            for (size_t y = 0; y < ny; y++)
                for (size_t z = 0; z < nz; z++) {
                    const float mx = (edges[0][x] + edges[0][x + 1]) / 2;
                    const float my = (edges[1][y] + edges[1][y + 1]) / 2;
                    const float mz = (edges[2][z] + edges[2][z + 1]) / 2;
                    if (!inside(mx, my, mz))
                        continue;
                    const size_t bit = z + y * nz + x * nz * ny;
                    shape.cells.storage[bit / 8] |= static_cast<uint8_t>(1u << (bit % 8));
                }
        shape.xCoordinates = std::move(edges[0]);
        shape.yCoordinates = std::move(edges[1]);
        shape.zCoordinates = std::move(edges[2]);
        return shape;
    }

    size_t VoxelShapes::LoadBuiltin() {
        packet = {};
        const auto add = [&](const char* name, std::vector<VoxelBox> boxes) {
            packet.nameMap.push_back({name, static_cast<uint16_t>(packet.shapes.size())});
            packet.shapes.push_back(ToCells(boxes));
        };
        add("minecraft:empty", {});
        add("minecraft:full_block", {{{0, 0, 0}, {1, 1, 1}}});
        add("minecraft:fence", {{{.375f, 0, .375f}, {.625f, 1, .625f}}});
        add("minecraft:anvil", {{{.125f, 0, 0}, {.875f, .25f, 1}},
                                {{.25f, .25f, .125f}, {.75f, .75f, .875f}},
                                {{0, .75f, 0}, {1, 1, 1}}});
        add("minecraft:farmland", {{{0, 0, 0}, {1, .9375f, 1}}});
        add("minecraft:grass_path", {{{0, 0, 0}, {1, .9375f, 1}}});
        add("minecraft:soul_sand", {{{0, 0, 0}, {1, .875f, 1}}});
        add("minecraft:lily_pad", {{{.0625f, 0, .0625f}, {.9375f, .09375f, .9375f}}});
        add("minecraft:cactus", {{{.0625f, 0, .0625f}, {.9375f, .9375f, .9375f}}});
        add("minecraft:bed", {{{0, 0, 0}, {1, .5625f, 1}}});
        return packet.nameMap.size();
    }
}
