#include "../support/TempDirectory.hpp"
#include "client/systems/blocks/BlockLibrary.hpp"
#include "client/systems/blocks/ScaffoldingModel.hpp"
#include "client/systems/gfx/Tessellator.hpp"
#include "client/systems/renderer/chunk/ChunkMesher.hpp"
#include "world/level/block/Blocks.hpp"

#include <gtest/gtest.h>
#include <algorithm>
#include <array>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <vector>

namespace fs = std::filesystem;
using namespace perlin;

namespace {
    enum Side { Down, Up, North, South, West, East };
    using Corner = std::array<float, 2>;

    // The texture coordinates of a face at its top left, bottom left, bottom right and top right corner.
    using Turned = std::array<Corner, 4>;

    std::vector<const ModelQuad*> Faces(const std::vector<ModelQuad>& model, Side side, int texture,
                                        std::array<float, 3> lo, std::array<float, 3> hi) {
        std::vector<const ModelQuad*> found;
        for (const ModelQuad& quad : model) {
            std::array<float, 3> min{16, 16, 16}, max{};
            for (const auto& corner : quad.pos)
                for (int k = 0; k < 3; ++k) {
                    min[k] = std::min(min[k], corner[k] * 16);
                    max[k] = std::max(max[k], corner[k] * 16);
                }
            if (quad.dir == side && quad.tex == texture && min == lo && max == hi)
                found.push_back(&quad);
        }
        return found;
    }

    testing::AssertionResult HasFace(bool hanging, Side side, int texture, std::array<float, 3> lo,
                                     std::array<float, 3> hi, const Turned& uv) {
        const auto faces = Faces(scaffolding::Model(hanging), side, texture, lo, hi);
        if (faces.size() != 1)
            return testing::AssertionFailure() << faces.size() << " faces";
        for (int i = 0; i < 4; ++i)
            if (faces[0]->uv[i][0] != uv[i][0] || faces[0]->uv[i][1] != uv[i][1])
                return testing::AssertionFailure()
                       << "corner " << i << " is at " << faces[0]->uv[i][0] << "," << faces[0]->uv[i][1];
        return testing::AssertionSuccess();
    }

    Turned UvRect(float u0, float v0, float u1, float v1, int turns = 0) {
        const Turned upright{{{u0, v0}, {u0, v1}, {u1, v1}, {u1, v0}}};
        Turned turned;
        for (int i = 0; i < 4; ++i)
            turned[i] = upright[(i + turns) % 4];
        return turned;
    }

    void Write(const fs::path& path, std::string_view contents) {
        fs::create_directories(path.parent_path());
        std::ofstream(path, std::ios::binary) << contents;
    }

    // An uncompressed 16x16 image of one shade.
    void WriteImage(const fs::path& file, char shade) {
        fs::create_directories(file.parent_path());
        const char header[18] = {0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 16, 0, 16, 0, 32, 8};
        std::ofstream out(file, std::ios::binary);
        out.write(header, sizeof(header));
        for (int i = 0; i < 16 * 16; ++i)
            out.put(shade).put(shade).put(shade).put('\xff');
    }

    void WritePack(const fs::path& root) {
        const fs::path pack = root / "resource_pack";
        Write(root / "metadata/vanilladata_modules/mojang-blocks.json", R"({
            "block_properties":[
                {"name":"stability","type":"int","values":[{"value":0},{"value":1}]},
                {"name":"stability_check","type":"bool","values":[{"value":false},{"value":true}]}],
            "data_items":[{"name":"minecraft:stone"},
                {"name":"minecraft:scaffolding","properties":[{"name":"stability"},{"name":"stability_check"}]}]})");
        Write(pack / "blocks.json", R"({
            "stone":{"textures":"stone"},
            "scaffolding":{"textures":{"up":"top","side":"side","down":"bottom"}}})");
        Write(pack / "textures/terrain_texture.json", R"({"texture_data":{
            "stone":{"textures":"textures/blocks/stone"},
            "top":{"textures":"textures/blocks/top"},
            "side":{"textures":"textures/blocks/side"},
            "bottom":{"textures":"textures/blocks/bottom"}}})");
        char shade = 10;
        for (const char* name : {"stone", "top", "side", "bottom"})
            WriteImage(pack / "textures/blocks" / (std::string(name) + ".tga"), shade += 20);
    }

    int CountQuads(const Tessellator& mesh, uint16_t block, int y) {
        return static_cast<int>(std::ranges::count_if(mesh.Quads(), [&](const QuadInfo& quad) {
            return quad.block == block && quad.by == static_cast<float>(y);
        }));
    }
}

TEST(ScaffoldingModel, LegsShowTheStripOfTheirPlace) {
    EXPECT_TRUE(HasFace(false, West, scaffolding::kSide, {0, 0, 0}, {0, 16, 2}, UvRect(0, 0, 2, 16)));
    EXPECT_TRUE(HasFace(false, North, scaffolding::kSide, {0, 0, 0}, {2, 16, 0}, UvRect(14, 0, 16, 16)));
    EXPECT_TRUE(HasFace(false, East, scaffolding::kSide, {16, 0, 14}, {16, 16, 16}, UvRect(0, 0, 2, 16)));
    EXPECT_TRUE(HasFace(false, Up, scaffolding::kTop, {14, 16, 0}, {16, 16, 2}, UvRect(14, 0, 16, 2)));
    EXPECT_TRUE(HasFace(false, Down, scaffolding::kBottom, {0, 0, 14}, {2, 0, 16}, UvRect(0, 14, 2, 16)));
}

TEST(ScaffoldingModel, UpperBarsShowTheTopOfTheSideTexture) {
    EXPECT_TRUE(HasFace(false, North, scaffolding::kSide, {2, 14, 0}, {14, 16, 0}, UvRect(2, 0, 14, 2)));
    EXPECT_TRUE(HasFace(false, South, scaffolding::kSide, {2, 14, 2}, {14, 16, 2}, UvRect(2, 0, 14, 2)));
    EXPECT_TRUE(HasFace(false, East, scaffolding::kSide, {16, 14, 2}, {16, 16, 14}, UvRect(14, 0, 2, 2)));
    EXPECT_TRUE(HasFace(false, West, scaffolding::kSide, {14, 14, 2}, {14, 16, 14}, UvRect(14, 0, 2, 2)));
    EXPECT_TRUE(HasFace(false, East, scaffolding::kSide, {2, 14, 2}, {2, 16, 14}, UvRect(2, 0, 14, 2)));
    EXPECT_TRUE(HasFace(false, North, scaffolding::kSide, {2, 14, 14}, {14, 16, 14}, UvRect(14, 0, 2, 2)));
}

TEST(ScaffoldingModel, TheUndersideOfTheBarsTurnsAroundTheBlock) {
    const auto underside = [](std::array<float, 3> lo, std::array<float, 3> hi, int turns) {
        return HasFace(false, Down, scaffolding::kBottom, lo, hi, UvRect(2, 14, 14, 16, turns));
    };
    EXPECT_TRUE(underside({2, 14, 0}, {14, 14, 2}, 0));
    EXPECT_TRUE(underside({14, 14, 2}, {16, 14, 14}, 1));
    EXPECT_TRUE(underside({2, 14, 14}, {14, 14, 16}, 2));
    EXPECT_TRUE(underside({0, 14, 2}, {2, 14, 14}, 3));
}

TEST(ScaffoldingModel, ThePlateHasTwoSides) {
    const auto& model = scaffolding::Model(false);
    EXPECT_TRUE(HasFace(false, Up, scaffolding::kTop, {2, 16, 2}, {14, 16, 14}, UvRect(2, 2, 14, 14)));
    const auto under = std::ranges::find_if(model, [](const ModelQuad& quad) {
        return quad.dir == Down && quad.tex == scaffolding::kTop;
    });
    ASSERT_NE(under, model.end());
    EXPECT_NEAR(under->pos[0][1], 0.996f, 1e-6f);
    EXPECT_EQ(under->cull, -1);
}

TEST(ScaffoldingModel, OnlyAHangingOneHasBarsAtItsFeet) {
    EXPECT_FALSE(HasFace(false, North, scaffolding::kSide, {2, 0, 0}, {14, 2, 0}, UvRect(2, 14, 14, 16)));
    EXPECT_TRUE(HasFace(true, North, scaffolding::kSide, {2, 0, 0}, {14, 2, 0}, UvRect(2, 14, 14, 16)));
    EXPECT_TRUE(HasFace(true, East, scaffolding::kSide, {16, 0, 2}, {16, 2, 14}, UvRect(2, 14, 14, 16)));
    EXPECT_TRUE(HasFace(true, Up, scaffolding::kBottom, {2, 2, 0}, {14, 2, 2}, UvRect(2, 0, 14, 2)));
    EXPECT_TRUE(HasFace(true, Up, scaffolding::kBottom, {14, 2, 2}, {16, 2, 14}, UvRect(2, 14, 14, 16, 1)));
    EXPECT_EQ(scaffolding::Model(true).size() - scaffolding::Model(false).size(), size_t{16});
}

TEST(ScaffoldingMesh, FollowsTheStateAndTheBlocksAround) {
    const perlin::test::TempDirectory temporary;
    const auto& root = temporary.Path();
    WritePack(root);
    BlockLibrary blocks;
    ASSERT_TRUE(blocks.EnsureLoaded((root / "perlin").string(), (root / "resource_pack").string()));

    auto& palette = BlockRegistry::Instance();
    const auto scaffold = [&](int stability, bool hanging) {
        return palette.Intern("minecraft:scaffolding",
                              {{"stability", int32_t{stability}}, {"stability_check", hanging}});
    };
    const uint16_t standing = scaffold(1, false), hanging = scaffold(1, true);
    Level level;
    level.EnsureChunk(0, 0);
    level.SetBlock(4, 0, 4, palette.Intern("minecraft:stone"));
    level.SetBlock(4, 1, 4, standing);
    level.SetBlock(4, 2, 4, standing);
    level.SetBlock(8, 1, 4, hanging);

    Tessellator::SetCaptureQuadInfo(true);
    Tessellator mesh;
    mesh.Begin();
    BuildChunkMesh(level, {0, 0}, mesh, &blocks, nullptr, nullptr, TerrainLighting::BedrockStyle);
    mesh.End();

    const int all = static_cast<int>(scaffolding::Model(false).size());
    EXPECT_EQ(CountQuads(mesh, standing, 1), all - 4) << "the stone hides the feet";
    EXPECT_EQ(CountQuads(mesh, standing, 2), all) << "a scaffolding below hides nothing";
    EXPECT_EQ(CountQuads(mesh, hanging, 1), static_cast<int>(scaffolding::Model(true).size()));

    const auto& look = blocks.Look(standing);
    for (size_t i = 0; i < mesh.Quads().size(); ++i) {
        const Vertex* face = &mesh.Vertices()[4 * i];
        if (mesh.Quads()[i].block != standing || mesh.Quads()[i].by != 2)
            continue;
        EXPECT_EQ(mesh.Quads()[i].layer, static_cast<uint8_t>(RenderLayer::CutoutCull));
        const bool top = std::all_of(face, face + 4, [](const Vertex& v) {
            return v.y == 3.0f;
        });
        if (!top)
            continue;
        for (int k = 0; k < 4; ++k) {
            EXPECT_EQ(face[k].light >> 16, static_cast<uint32_t>(look.top));
            EXPECT_NEAR(face[k].u, face[k].x - 4, 1e-4f);
            EXPECT_NEAR(face[k].v, face[k].z - 4, 1e-4f);
            EXPECT_EQ(face[k].rgba, PackColor(1, 1, 1)) << "nothing around darkens a scaffolding";
        }
    }
}
