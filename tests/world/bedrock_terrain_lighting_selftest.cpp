#include "client/systems/gfx/Tessellator.hpp"
#include "client/systems/renderer/chunk/mesh/BlockMesher.hpp"
#include "world/level/block/BlockPalette.hpp"

#include <gtest/gtest.h>
#include <algorithm>
#include <optional>

using namespace perlin;

namespace {
    constexpr int kBlockY = 3;

    std::shared_ptr<Tessellator> Build(Level& level, MeshReuse& reuse, TerrainLighting lighting) {
        auto mesh = std::make_shared<Tessellator>();
        mesh->Begin();
        BuildChunkMesh(level, {0, 0}, *mesh, nullptr, nullptr, &reuse, lighting);
        mesh->End();
        reuse.mesh = mesh;
        return mesh;
    }

    bool CheckHorizontalFace(const Tessellator& mesh, int y, float dimming) {
        const uint32_t expected = PackColor(0.6f * dimming, 0.6f * dimming, 0.6f * dimming);
        const auto& vertices = mesh.Vertices();
        for (size_t quad = 0; quad + 3 < vertices.size(); quad += 4) {
            const auto first = vertices.begin() + quad;
            if (std::all_of(first, first + 4, [=](const Vertex& v) {
                    return v.y == y;
                }))
                return std::all_of(first, first + 4, [=](const Vertex& v) {
                    return v.rgba == expected;
                });
        }
        return false;
    }
}

TEST(BedrockTerrainLighting, MaterialOcclusion) {
    BlockAppearance appearance{};
    appearance.ambientOcclusionExponent = 2.0f;
    using mesh_detail::MaterialOcclusion;
    EXPECT_EQ(MaterialOcclusion(0.5f, &appearance, TerrainLighting::Java), 0.5f)
        << "wrong material or profile ambient occlusion override";
    EXPECT_EQ(MaterialOcclusion(0.5f, &appearance, TerrainLighting::Bedrock), 0.5f);
    EXPECT_EQ(MaterialOcclusion(0.5f, &appearance, TerrainLighting::BedrockStyle), 0.25f);
    EXPECT_EQ(MaterialOcclusion(0.5f, &appearance, TerrainLighting::BedrockStyleJavaLighting), 0.5f);
    EXPECT_EQ(MaterialOcclusion(0.5f, &appearance, TerrainLighting::BedrockStyle, 0.0f), 1.0f);
}

TEST(BedrockTerrainLighting, SwitchingTheModeRebuildsTheMesh) {
    Level level;
    level.EnsureChunk(0, 0);
    auto& palette = BlockPalette::Instance();
    level.SetBlock(4, kBlockY, 4, palette.Intern(BlockPalette::HashState("minecraft:netherrack", {})));

    MeshReuse reuse;
    std::optional<TerrainLighting> previous;
    for (TerrainLighting lighting :
         {TerrainLighting::Java, TerrainLighting::BedrockNether, TerrainLighting::BedrockNether,
          TerrainLighting::Bedrock, TerrainLighting::BedrockStyle, TerrainLighting::BedrockStyleNether,
          TerrainLighting::BedrockStyleJavaLighting, TerrainLighting::Java}) {
        const bool nether =
            lighting == TerrainLighting::BedrockNether || lighting == TerrainLighting::BedrockStyleNether;
        const auto mesh = Build(level, reuse, lighting);
        ASSERT_TRUE(CheckHorizontalFace(*mesh, kBlockY + 1, nether ? 0.9f : 1.0f))
            << "wrong horizontal face colours in lighting mode " << static_cast<int>(lighting);
        ASSERT_TRUE(CheckHorizontalFace(*mesh, kBlockY, nether ? 0.9f : 0.5f))
            << "wrong horizontal face colours in lighting mode " << static_cast<int>(lighting);
        ASSERT_EQ((reuse.copied > 0), (previous == lighting))
            << "lighting-mode switches must rebuild cached mesh sections";
        previous = lighting;
    }
}
