#include "client/systems/renderer/chunk/mesh/LiquidFaceClip.hpp"
#include <gtest/gtest.h>
#include <bit>
#include <cmath>

using namespace perlin::mesh_detail::liquidclip;
namespace {}

TEST(LiquidFaceClip, ShapesCoverTheirFaces) {
    EXPECT_EQ(Slab(false), 0x33);
    EXPECT_EQ(Slab(true), 0xcc);
    EXPECT_EQ(Stair(0, false, 0), 0xbb);
    for (int dir = 0; dir < 4; ++dir)
        for (bool top : {false, true})
            for (int corner = 0; corner < 5; ++corner) {
                const Mask mask = Stair(dir, top, corner);
                EXPECT_EQ(std::popcount(mask), (corner == 0 ? 6 : corner <= 2 ? 7 : 5));
                for (int x = 0; x < 2; ++x)
                    for (int z = 0; z < 2; ++z) {
                        EXPECT_TRUE(Occupied(mask, x, top, z));
                        EXPECT_EQ(Occupied(mask, x, 0, z), Occupied(Stair(dir, !top, corner), x, 1, z));
                    }
            }
    // Check every pair of partial shapes against each boundary cell.
    std::array<Mask, 43> masks{};
    masks[1] = Slab(false);
    masks[2] = Slab(true);
    int k = 3;
    for (int dir = 0; dir < 4; ++dir)
        for (bool top : {false, true})
            for (int corner = 0; corner < 5; ++corner)
                masks[k++] = Stair(dir, top, corner);
    for (Mask own : masks)
        for (Mask adj : masks)
            for (int axis : {0, 2})
                for (int sign : {-1, 1})
                    for (int a = 0; a < 2; ++a)
                        for (int b = 0; b < 2; ++b) {
                            int edge = sign > 0;
                            const Bounds box =
                                FaceBounds(own, adj, axis == 0 ? sign : 0, 0, axis == 2 ? sign : 0, a, b);
                            const bool occupied =
                                axis == 0 ? Occupied(own, edge, b, a) || Occupied(adj, 1 - edge, b, a)
                                          : Occupied(own, a, b, edge) || Occupied(adj, a, b, 1 - edge);
                            EXPECT_EQ(box.visible, !occupied);
                            EXPECT_EQ(box.lo[1], b * 0.5f);
                            EXPECT_EQ(box.hi[1], (b + 1) * 0.5f);
                        }
}

TEST(LiquidFaceClip, ClipsPolygons) {
    // Clip a sloped liquid triangle and ensure interpolated UVs and shape
    // preserve its original plane instead of flattening the surface.
    Polygon p;
    p.count = 3;
    p.v[0] = {{{0, 0.25f, 0}}, {{0, 0}}};
    p.v[1] = {{{1, 0.75f, 0}}, {{1, 0}}};
    p.v[2] = {{{1, 0.75f, 1}}, {{1, 1}}};
    p = Clip(p, 0, 0.5f, true);
    p = Clip(p, 2, 0.5f, false);
    EXPECT_GE(p.count, 3);
    for (int i = 0; i < p.count; ++i) {
        const auto& v = p.v[i];
        EXPECT_GE(v.position[0], 0.5f);
        EXPECT_LE(v.position[2], 0.5f);
        EXPECT_NEAR(v.position[1], (0.25f + 0.5f * v.position[0]), 1e-6f);
        EXPECT_EQ(v.position[0], v.uv[0]);
        EXPECT_EQ(v.position[2], v.uv[1]);
    }
}

TEST(LiquidFaceClip, HiddenFacesAreNotVisible) {
    EXPECT_FALSE(FaceBounds(Stair(0, false, 0), 0, 0, 1, 0, 1, 0).visible);
    EXPECT_GT(FaceBounds(Stair(0, false, 0), 0, 0, 1, 0, 0, 0).lo[1], 0.5f);
    EXPECT_LT(FaceBounds(0, Slab(false), 0, 1, 0, 0, 0).hi[1], 1.0f);
    EXPECT_FALSE(FaceBounds(0, Slab(true), 0, -1, 0, 0, 0).visible);
}
