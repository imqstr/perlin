#include "../support/TempDirectory.hpp"
#include "client/systems/blocks/BlockLibrary.hpp"
#include "client/systems/gfx/Tessellator.hpp"
#include "client/systems/renderer/chunk/ChunkMesher.hpp"
#include "world/level/block/Blocks.hpp"
#include "world/level/lighting/LightRegistry.hpp"

#include <gtest/gtest.h>
#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <vector>

namespace fs = std::filesystem;
using namespace perlin;

namespace {
    void Write(const fs::path& path, std::string_view contents) {
        fs::create_directories(path.parent_path());
        std::ofstream(path, std::ios::binary) << contents;
    }

    // An uncompressed 16x16 image of one shade, with a clear pixel when it is glass.
    void WriteImage(const fs::path& file, char shade, bool glass) {
        fs::create_directories(file.parent_path());
        const char header[18] = {0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 16, 0, 16, 0, 32, 8};
        std::ofstream out(file, std::ios::binary);
        out.write(header, sizeof(header));
        for (int i = 0; i < 16 * 16; ++i)
            out.put(shade).put(shade).put(shade).put(glass && i == 40 ? '\0' : '\xff');
    }

    void WritePack(const fs::path& root) {
        const fs::path pack = root / "resource_pack";
        Write(root / "metadata/vanilladata_modules/mojang-blocks.json", R"({
            "block_properties":[{"name":"liquid_depth","type":"int","values":[{"value":0},{"value":3}]}],
            "data_items":[{"name":"minecraft:stone"},{"name":"minecraft:glass"},
                {"name":"minecraft:lava","properties":[{"name":"liquid_depth"}]}]})");
        Write(pack / "blocks.json", R"({
            "stone":{"textures":"stone"},"glass":{"textures":"glass"},
            "lava":{"textures":{"up":"still_lava","side":"flowing_lava","down":"still_lava"}}})");
        Write(pack / "textures/terrain_texture.json", R"({"texture_data":{
            "stone":{"textures":"textures/blocks/stone"},
            "glass":{"textures":"textures/blocks/glass"},
            "still_lava":{"textures":"textures/blocks/lava_still"},
            "flowing_lava":{"textures":"textures/blocks/lava_flow"}}})");
        char shade = 10;
        for (const std::string name : {"stone", "glass", "lava_still", "lava_flow"})
            WriteImage(pack / "textures/blocks" / (name + ".tga"), shade += 20, name == "glass");
    }

    class LiquidSurface : public testing::Test {
    protected:
        void SetUp() override {
            const auto& root = temporary.Path();
            WritePack(root);
            ASSERT_TRUE(blocks.EnsureLoaded((root / "perlin").string(), (root / "resource_pack").string()));
            stone = BlockRegistry::Instance().Intern("minecraft:stone");
            glass = BlockRegistry::Instance().Intern("minecraft:glass");
            lava = BlockRegistry::Instance().Intern("minecraft:lava", {{"liquid_depth", int32_t{0}}});
            level.EnsureChunk(0, 0);
        }

        void Build(TerrainLighting lighting) {
            Tessellator::SetCaptureQuadInfo(true);
            mesh.Begin();
            BuildChunkMesh(level, {0, 0}, mesh, &blocks, nullptr, nullptr, lighting);
            mesh.End();
        }

        // The first quad of the lava at a block that every vertex agrees with.
        template <class Matches> const Vertex* Find(int x, int y, int z, Matches&& matches) const {
            for (size_t i = 0; i < mesh.Quads().size(); ++i) {
                const QuadInfo& quad = mesh.Quads()[i];
                const Vertex* face = &mesh.Vertices()[4 * i];
                if (quad.block == lava && quad.bx == static_cast<float>(x) &&
                    quad.by == static_cast<float>(y) && quad.bz == static_cast<float>(z) &&
                    std::all_of(face, face + 4, matches))
                    return face;
            }
            return nullptr;
        }
        const Vertex* Top(int x, int y, int z) const {
            return Find(x, y, z, [y](const Vertex& v) {
                return v.y > static_cast<float>(y) + 0.1f;
            });
        }
        const Vertex* North(int x, int y, int z) const {
            return Find(x, y, z, [z](const Vertex& v) {
                return v.z < static_cast<float>(z) + 0.01f;
            });
        }
        const Vertex* West(int x, int y, int z) const {
            return Find(x, y, z, [x](const Vertex& v) {
                return v.x < static_cast<float>(x) + 0.01f;
            });
        }

        const perlin::test::TempDirectory temporary;
        BlockLibrary blocks;
        Level level;
        Tessellator mesh;
        uint16_t stone = 0, glass = 0, lava = 0;
    };
}

TEST_F(LiquidSurface, StaysVisibleUnderACeiling) {
    level.SetBlock(4, 0, 4, lava);
    level.SetBlock(4, 1, 4, stone);
    Build(TerrainLighting::Java);
    EXPECT_FALSE(Top(4, 0, 4)) << "the Java look hides it";
    Build(TerrainLighting::BedrockStyle);
    const Vertex* top = Top(4, 0, 4);
    ASSERT_TRUE(top);
    EXPECT_LT(top->y, 0.9f);
}

TEST_F(LiquidSurface, IsHiddenWhenNothingCanLookUnderTheCeiling) {
    for (int x = 3; x <= 5; ++x)
        for (int z = 3; z <= 5; ++z) {
            level.SetBlock(x, 0, z, lava);
            level.SetBlock(x, 1, z, stone);
        }
    Build(TerrainLighting::BedrockStyle);
    EXPECT_FALSE(Top(4, 0, 4));
    EXPECT_TRUE(Top(3, 0, 4));

    level.SetBlock(5, 1, 5, 0);
    Build(TerrainLighting::BedrockStyle);
    EXPECT_TRUE(Top(4, 0, 4)) << "the open corner shows the surface";
}

TEST_F(LiquidSurface, ASeaHasFacesOnlyWhereItEnds) {
    const uint16_t flowing =
        BlockRegistry::Instance().Intern("minecraft:lava", {{"liquid_depth", int32_t{3}}});
    for (int x = 0; x < 16; ++x)
        for (int z = 0; z < 16; ++z)
            for (int y = 0; y < 5; ++y)
                level.SetBlock(x, y, z, y == 2 && z == 3 ? flowing : lava);
    level.SetBlock(8, 2, 8, glass);
    level.SetLiquid(3, 2, 12, lava);
    level.SetBlock(3, 2, 12, glass);
    const auto hasFace = [this](int x, int y, int z) {
        return Find(x, y, z, [](const Vertex&) {
                   return true;
               }) != nullptr;
    };
    for (const auto lighting : {TerrainLighting::Java, TerrainLighting::BedrockStyle}) {
        Build(lighting);
        EXPECT_FALSE(hasFace(8, 2, 5));
        EXPECT_FALSE(hasFace(8, 1, 3)) << "lava of another depth hides it as well";
        EXPECT_TRUE(North(8, 2, 9)) << "the glass shows the lava behind it";
        EXPECT_FALSE(hasFace(3, 2, 13)) << "the glass here stands in lava";
        EXPECT_TRUE(Top(8, 4, 5));
        EXPECT_TRUE(West(0, 2, 5)) << "no chunk is next to it";
    }
}

TEST_F(LiquidSurface, ShowsTheStillTextureBehindGlass) {
    level.SetBlock(4, 0, 4, lava);
    level.SetBlock(4, 0, 3, glass);
    Build(TerrainLighting::BedrockStyle);
    const auto& look = blocks.Look(lava);
    ASSERT_NE(look.bottom, look.side);

    const Vertex* behind = North(4, 0, 4);
    const Vertex* open = West(4, 0, 4);
    ASSERT_TRUE(behind && open);
    for (int i = 0; i < 4; ++i) {
        EXPECT_EQ(behind[i].light >> 16, static_cast<uint32_t>(look.bottom));
        EXPECT_NEAR(behind[i].u, behind[i].x - 4, 1e-4f);
        EXPECT_NEAR(behind[i].v, 1 - behind[i].y, 1e-4f);
        EXPECT_NEAR(behind[i].z, 4.001f, 1e-4f) << "it does not share the plane of the glass";
        EXPECT_EQ(open[i].light >> 16, static_cast<uint32_t>(look.side));
        EXPECT_NEAR(open[i].v, 0.5f * (1 - open[i].y), 1e-4f);
    }
}

TEST_F(LiquidSurface, SidesAreAllEquallyDark) {
    const float shade = LightRegistry::Instance().Resolve(lava).emission > 0 ? 0.9f : 0.6f;
    level.SetBlock(4, 0, 4, lava);
    Build(TerrainLighting::BedrockStyleNether);
    const Vertex* north = North(4, 0, 4);
    const Vertex* west = West(4, 0, 4);
    const Vertex* top = Top(4, 0, 4);
    ASSERT_TRUE(north && west && top);
    EXPECT_EQ(north->rgba, PackColor(shade, shade, shade));
    EXPECT_EQ(west->rgba, north->rgba);
    EXPECT_EQ(top->rgba, PackColor(1, 1, 1)) << "the Nether does not dim it";
}

TEST(LiquidTexture, AFlowingFrameKeepsItsPixels) {
    const perlin::test::TempDirectory temporary;
    const auto& root = temporary.Path();
    WritePack(root);
    {
        // Two frames of 32 pixels, with a checkerboard that any scaling would blur.
        const char header[18] = {0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 32, 0, 64, 0, 32, 8};
        std::ofstream out(root / "resource_pack/textures/blocks/lava_flow.tga", std::ios::binary);
        out.write(header, sizeof(header));
        for (int y = 0; y < 64; ++y)
            for (int x = 0; x < 32; ++x) {
                const char shade = (x + y) % 2 ? 'z' : ' ';
                out.put(shade).put(shade).put(shade).put('\xff');
            }
    }
    BlockLibrary blocks;
    blocks.SetTexturePack(false);
    ASSERT_TRUE(blocks.EnsureLoaded((root / "perlin").string(), (root / "resource_pack").string()));
    const uint16_t lava = BlockRegistry::Instance().Intern("minecraft:lava", {{"liquid_depth", int32_t{0}}});

    std::vector<uint8_t> pixels;
    ASSERT_TRUE(blocks.TilePixels(blocks.Look(lava).side, pixels));
    ASSERT_EQ(pixels.size(), size_t{32 * 32 * 4});
    for (size_t x = 0; x + 1 < 32; ++x)
        EXPECT_NE(pixels[x * 4], pixels[(x + 1) * 4]) << "column " << x;
}
