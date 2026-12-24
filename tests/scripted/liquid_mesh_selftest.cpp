#include "../support/Arguments.hpp"
#include "client/systems/blocks/BlockLibrary.hpp"
#include "client/systems/gfx/Tessellator.hpp"
#include "client/systems/renderer/chunk/ChunkMesher.hpp"
#include "world/level/block/BlockPalette.hpp"

#include <gtest/gtest.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <span>
#include <string>

using namespace perlin;

namespace {
    bool Near(float a, float b) {
        return std::abs(a - b) < 0.0001f;
    }

    uint16_t LiquidId(const char* name, int depth) {
        auto& palette = BlockPalette::Instance();
        return palette.Intern(
            BlockPalette::HashState(name, {{"liquid_depth", {BlockPalette::StateValue::Int, depth, {}}}}));
    }

    std::span<const Vertex> Face(const Tessellator& mesh, int x, int z, bool top) {
        for (size_t i = 0; i < mesh.Quads().size(); ++i) {
            const QuadInfo& quad = mesh.Quads()[i];
            if (quad.bx != x || quad.by != 0 || quad.bz != z)
                continue;
            const auto face = std::span(mesh.Vertices()).subspan(i * 4, 4);
            const bool raised = std::ranges::any_of(face, [](const Vertex& v) {
                return v.y > 0.0f;
            });
            const bool north = std::ranges::all_of(face, [z](const Vertex& v) {
                return v.z == z;
            });
            const bool entirelyRaised = std::ranges::all_of(face, [](const Vertex& v) {
                return v.y > 0.0f;
            });
            if (top ? entirelyRaised : raised && north)
                return face;
        }
        return {};
    }

    bool CheckTop(const Tessellator& mesh, int x, int z, int tile, const std::array<float, 4>& heights,
                  const std::array<std::array<float, 2>, 4>& uvs) {
        const auto face = Face(mesh, x, z, true);
        return !face.empty() && std::ranges::all_of(face, [&](const Vertex& v) {
            const int dx = v.x == x + 1, dz = v.z == z + 1;
            if (v.x != x + dx || v.z != z + dz)
                return false;
            const int corner = dx + 2 * dz;
            return (v.light >> 16) == static_cast<uint32_t>(tile) && Near(v.y, heights[corner] - 0.001f) &&
                   Near(v.u, uvs[corner][0]) && Near(v.v, uvs[corner][1]);
        });
    }

    bool CheckNorthSide(const Tessellator& mesh, int x, int z, int tile) {
        const auto face = Face(mesh, x, z, false);
        return !face.empty() && std::ranges::all_of(face, [&](const Vertex& v) {
            return (v.light >> 16) == static_cast<uint32_t>(tile) && Near(v.u, 0.5f * (v.x - x)) &&
                   Near(v.v, 0.5f * (1.0f - v.y));
        });
    }

    void Build(Level& level, Tessellator& mesh, BlockLibrary& blocks) {
        mesh.Begin();
        BuildChunkMesh(level, {0, 0}, mesh, &blocks, nullptr);
        mesh.End();
    }
}

TEST(LiquidMesh, FollowsDepthAndNeighbours) {
    const auto& arguments = perlin::test::arguments();
    ASSERT_GE(arguments.size(), 2) << "expects a pack folder and a cache folder";
    BlockLibrary blocks;
    EXPECT_TRUE(blocks.EnsureLoaded(arguments[1], arguments[0] + "/vanilla/resource_pack"));

    const auto falling = LiquidId("minecraft:water", 13);
    const auto water = LiquidId("minecraft:water", 4);
    const auto lava = LiquidId("minecraft:lava", 0);
    const auto& waterLook = blocks.Look(water);
    const auto& lavaLook = blocks.Look(lava);
    EXPECT_TRUE(waterLook.top);
    EXPECT_TRUE(waterLook.side);
    EXPECT_NE(waterLook.top, waterLook.side);
    EXPECT_TRUE(lavaLook.top);
    EXPECT_TRUE(lavaLook.side);
    EXPECT_NE(lavaLook.top, lavaLook.side);

    Level level;
    level.EnsureChunk(0, 0);
    level.EnsureChunk(1, 0);
    level.SetBlock(4, 0, 4, falling);
    level.SetBlock(3, 0, 3, falling);
    level.SetBlock(3, 1, 3, falling);
    level.SetBlock(15, 0, 6, water);
    level.SetLiquid(16, 0, 6, LiquidId("minecraft:water", 7));
    level.SetBlock(9, 0, 12, lava);
    level.SetBlock(9, 0, 13, LiquidId("minecraft:lava", 4));
    level.SetBlock(11, 0, 2, falling);
    level.SetBlock(11, 1, 2, falling);

    Tessellator::SetCaptureQuadInfo(true);
    Tessellator mesh;
    Build(level, mesh, blocks);

    constexpr std::array<std::array<float, 2>, 4> still = {{{0, 0}, {1, 0}, {0, 1}, {1, 1}}};
    constexpr std::array<std::array<float, 2>, 4> east = {
        {{0.75f, 0.25f}, {0.75f, 0.75f}, {0.25f, 0.25f}, {0.25f, 0.75f}}};
    constexpr std::array<std::array<float, 2>, 4> south = {
        {{0.25f, 0.25f}, {0.75f, 0.25f}, {0.25f, 0.75f}, {0.75f, 0.75f}}};
    constexpr float fallingRim = (80.0f / 9.0f) / 12;
    constexpr float waterRim = (4.0f / 9.0f) / 3;
    constexpr float joinedWater = (5.0f / 9.0f) / 4;
    constexpr float joinedLava = (84.0f / 9.0f) / 13;
    EXPECT_TRUE(CheckTop(mesh, 4, 4, blocks.Look(falling).top,
                         {fallingRim, fallingRim, fallingRim, fallingRim}, still))
        << "A disconnected diagonal or falling depth changed the water rim";
    EXPECT_TRUE(CheckTop(mesh, 15, 6, waterLook.side, {waterRim, joinedWater, waterRim, joinedWater}, east))
        << "Water mesh has incorrect heights or UVs at the chunk boundary";
    EXPECT_TRUE(CheckNorthSide(mesh, 15, 6, waterLook.side));
    EXPECT_TRUE(CheckTop(mesh, 9, 12, lavaLook.side, {fallingRim, fallingRim, joinedLava, joinedLava}, south))
        << "Flowing lava mesh has incorrect heights or UVs";
    EXPECT_TRUE(CheckNorthSide(mesh, 9, 12, lavaLook.side));

    const auto columnSide = Face(mesh, 11, 2, false);
    EXPECT_TRUE(Face(mesh, 11, 2, true).empty()) << "a liquid column has no surface inside";
    EXPECT_TRUE(std::ranges::any_of(columnSide, [](const Vertex& v) {
        return v.y == 1.0f && Near(v.v, 0.0f);
    })) << "the side of a liquid column reaches the next block";

    level.SetBlock(4, 0, 3, falling);
    Build(level, mesh, blocks);
    constexpr float connectedRim = (160.0f / 9.0f) / 22;
    EXPECT_TRUE(
        CheckTop(mesh, 4, 4, blocks.Look(falling).top, {1, connectedRim, fallingRim, fallingRim}, still))
        << "The liquid column did not raise the connected corner";
}
