#include "client/systems/blocks/BiomeTints.hpp"
#include "client/systems/blocks/BlockLibrary.hpp"
#include "client/systems/gfx/Tessellator.hpp"
#include "client/systems/renderer/FogDefs.hpp"
#include "client/systems/renderer/chunk/ChunkMesher.hpp"
#include "client/systems/renderer/chunk/mesh/BedrockPlants.hpp"
#include "client/systems/resources/TexturePack.hpp"
#include "util/FileIo.hpp"
#include "world/level/block/Blocks.hpp"

#include "../support/TempDirectory.hpp"
#include <gtest/gtest.h>
#include <algorithm>
#include <chrono>
#include <filesystem>
#include <miniz.h>
#include <string>
#include <vector>

using namespace perlin;
namespace fs = std::filesystem;

namespace {

    struct Fixture {
        const perlin::test::TempDirectory temporary;
        const fs::path& root = temporary.Path();
        fs::path rp = root / "resource_pack";

        static void Write(const fs::path& path, std::string_view content) {
            EXPECT_TRUE(file::Write(path, content)) << "could not write fixture";
        }

        template <typename Pixel> void Texture(const char* path, int size, Pixel pixel) {
            TextureAt(rp / path, size, pixel);
        }

        template <typename Pixel> static void TextureAt(const fs::path& path, int size, Pixel pixel) {
            std::vector<uint8_t> rgba;
            for (int y = 0; y < size; ++y)
                for (int x = 0; x < size; ++x) {
                    const uint32_t color = pixel(x, y);
                    for (int shift : {16, 8, 0, 24})
                        rgba.push_back(static_cast<uint8_t>(color >> shift));
                }
            size_t bytes = 0;
            void* png = tdefl_write_image_to_png_file_in_memory(rgba.data(), size, size, 4, &bytes);
            EXPECT_NE(png, nullptr) << "could not encode fixture image";
            if (png)
                Write(path, {static_cast<const char*>(png), bytes});
            mz_free(png);
        }

        void Assets() {
            // Bedrock 26.60 samples grass.png at (50,173) for plains and (76,112) for forest.
            Texture("textures/colormap/grass.png", 256, [](int x, int y) -> uint32_t {
                if (x == 50 && y == 173)
                    return 0xff92bc58;
                if (x == 76 && y == 112)
                    return 0xff79bf5a;
                return 0xffffffff;
            });
            Texture("textures/colormap/foliage.png", 16, [](int, int) {
                return 0xff32af58;
            });
            // The Bedrock swamp palette changes color at column 129 of the last row.
            Texture("textures/colormap/swamp_grass.png", 256, [](int x, int y) -> uint32_t {
                if (y != 255)
                    return 0xff4c763c;
                return x < 129 ? 0xff4c763c : 0xff6a7039;
            });
            const auto metadata = root / "metadata/vanilladata_modules";
            Write(metadata / "mojang-biomes.json", R"({"data_items":[
                {"id":1,"name":"fixture:plains"},
                {"id":6,"name":"fixture:swampland"},
                {"id":12,"name":"fixture:ice_plains"},
                {"id":29,"name":"fixture:roofed_forest"},
                {"id":192,"name":"fixture:cherry_grove"}]})");
            Write(root / "behavior_pack/biomes/plains.biome.json", R"({"minecraft:biome":{
                "description":{"identifier":"fixture:plains"},
                "components":{"minecraft:climate":{"temperature":0.8,"downfall":0.4}}}})");
            Write(root / "behavior_pack/biomes/roofed_forest.biome.json", R"({"minecraft:biome":{
                "description":{"identifier":"fixture:roofed_forest"},
                "components":{"minecraft:climate":{"temperature":0.7,"downfall":0.8}}}})");
            Write(root / "behavior_pack/biomes/ice_plains.biome.json", R"({"minecraft:biome":{
                "description":{"identifier":"fixture:ice_plains"},
                "components":{"minecraft:climate":{"temperature":0.0,"downfall":0.5}}}})");
            Write(rp / "biomes/roofed_forest.client_biome.json", R"({"minecraft:client_biome":{
                "description":{"identifier":"fixture:roofed_forest"},
                "components":{"minecraft:grass_appearance":{"grass_is_shaded":true}}}})");
            Write(rp / "biomes/swampland.client_biome.json", R"({"minecraft:client_biome":{
                "description":{"identifier":"fixture:swampland"},
                "components":{"minecraft:grass_appearance":{"color":{"color_map":"swamp_grass"}}}}})");
            Write(rp / "biomes/cherry_grove.client_biome.json", R"({"minecraft:client_biome":{
                "description":{"identifier":"fixture:cherry_grove"},
                "components":{"minecraft:grass_appearance":{"color":"#b6db61"}}}})");
            Write(metadata / "mojang-blocks.json", R"({
                "block_properties":[{"name":"upper_block_bit","type":"bool","values":[
                    {"value":false},{"value":true}]}],
                "data_items":[
                    {"name":"minecraft:grass_block","serialization_id":"tile.grass"},
                    {"name":"minecraft:short_grass","serialization_id":"tile.short_grass"},
                    {"name":"minecraft:bush","serialization_id":"tile.bush"},
                    {"name":"minecraft:tall_grass","serialization_id":"tile.tall_grass",
                     "properties":[{"name":"upper_block_bit"}]}]})");
            Write(rp / "blocks.json", R"({
                "grass":{"textures":{"up":"grass_top","down":"dirt","side":"grass_side"},
                    "carried_textures":{"up":"grass_carried","down":"dirt","side":"held_side"}},
                "short_grass":{"textures":"short_grass"},
                "bush":{"textures":"bush"},
                "tall_grass":{"textures":{"up":"tall_grass_top","down":"tall_grass_bottom","side":"sunflower_additional"}}})");
            Write(rp / "textures/terrain_texture.json", R"({"texture_data":{
                "grass_side":{"textures":{"path":"textures/blocks/grass_side","overlay_color":"#df6827"}},
                "held_side":{"textures":{"path":"textures/blocks/grass_side","overlay_color":"#00ff00"}},
                "short_grass":{"textures":"textures/blocks/tallgrass"},
                "bush":{"textures":"textures/blocks/bush"},
                "tall_grass_top":{"textures":"textures/blocks/double_plant_grass_top"},
                "tall_grass_bottom":{"textures":"textures/blocks/double_plant_grass_bottom"}}})");
            Texture("textures/blocks/grass_carried.png", 16, [](int, int) {
                return 0xff79c05a;
            });
            Texture("textures/blocks/grass_top.png", 16, [](int, int) {
                return 0xffcdcdcd;
            });
            Texture("textures/blocks/dirt.png", 16, [](int, int) {
                return 0xff835d3c;
            });
            Texture("textures/blocks/grass_side.png", 16, [](int, int y) {
                return y < 5 ? 0xffcdcdcd : 0x00835d3cu;
            });
            Texture("textures/blocks/bush.png", 16, [](int x, int) {
                return x < 6 ? 0xff939393u : 0u;
            });
            Texture("textures/blocks/tallgrass.png", 16, [](int x, int) {
                return x < 6 ? 0xff939393u : 0u;
            });
            Texture("textures/blocks/double_plant_grass_top.png", 16, [](int x, int) {
                return x < 6 ? 0xff9a9a9au : 0u;
            });
            Texture("textures/blocks/double_plant_grass_bottom.png", 16, [](int x, int) {
                return x < 6 ? 0xff747474u : 0u;
            });
        }
    };

    uint32_t Packed(uint32_t color, float shade = 1.0f) {
        const auto rgb = TintRgb(color);
        return PackColor(rgb[0] * shade, rgb[1] * shade, rgb[2] * shade);
    }

    testing::AssertionResult HasQuads(const Tessellator& mesh, int x, int y, int z, int tile, uint32_t color,
                                      int expected) {
        int found = 0;
        for (size_t i = 0; i < mesh.Quads().size(); i++) {
            const QuadInfo& quad = mesh.Quads()[i];
            const Vertex* vertices = mesh.Vertices().data() + i * 4;
            if (quad.bx != x || quad.by != y || quad.bz != z ||
                (tile >= 0 && (vertices[0].light >> 16) != tile))
                continue;
            const float shade = static_cast<float>(vertices[0].normal >> 24) / 255.0f;
            ++found;
            const auto packed = Packed(color, shade);
            if (!std::all_of(vertices, vertices + 4, [&](const Vertex& v) {
                    return v.rgba == packed;
                })) {
                return testing::AssertionFailure()
                       << std::hex << "got 0x" << vertices[0].rgba << ", expected 0x" << packed;
            }
        }
        // The hand-built cross and bundled double-sided models use two and four quads respectively.
        if (found != expected && !(expected == 2 && found == 4))
            return testing::AssertionFailure() << "found " << found << " quads";
        return testing::AssertionSuccess();
    }
}

class GrassBiomeTest : public testing::Test {
protected:
    void SetUp() override {
        fixture.Assets();
        rp = fixture.rp.string();
        ASSERT_TRUE(tints.EnsureLoaded(rp));
        ASSERT_TRUE(blocks.EnsureLoaded((fixture.root / "perlin").string(), rp));
        grass = id("minecraft:grass_block");
        shortGrass = id("minecraft:short_grass");
        tallLower = tallId(0);
        tallUpper = tallId(1);
        Tessellator::SetCaptureQuadInfo(true);
    }
    void TearDown() override {
        TexturePack::Instance().Close();
    }
    static uint16_t id(const char* name) {
        return BlockRegistry::Instance().Intern(name);
    }
    static uint16_t tallId(int upper) {
        return BlockRegistry::Instance().Intern("minecraft:tall_grass", {{"upper_block_bit", upper != 0}});
    }
    const BlockAppearance& ground() const {
        return blocks.Look(grass);
    }
    const BlockAppearance& tall() const {
        return blocks.Look(tallLower);
    }

    Fixture fixture;
    std::string rp, error;
    BiomeTints tints;
    BlockLibrary blocks;
    Tessellator mesh;
    std::array<uint8_t, 4096> biomes{};
    uint16_t grass = 0, shortGrass = 0, tallLower = 0, tallUpper = 0;
};

TEST_F(GrassBiomeTest, JavaAndBedrockTints) {
    EXPECT_EQ(tints.Grass("minecraft:plains"), TintRgb(0x91bd59)) << "wrong Java plains grass";
    EXPECT_EQ(tints.Grass("minecraft:roofed_forest"), TintRgb(0x507a32)) << "wrong Java dark forest grass";
    EXPECT_EQ(tints.Grass("minecraft:pale_garden"), TintRgb(0x778272)) << "wrong Java pale garden grass";
    EXPECT_EQ(tints.Grass("minecraft:ice_plains"), TintRgb(0x80b497)) << "wrong Java snowy grass";
    EXPECT_EQ(tints.Grass("minecraft:swampland", 0, 0), TintRgb(0x6a7039)) << "wrong Java swamp grass";
    EXPECT_EQ(tints.Grass("fixture:plains"), TintRgb(0x92bc58)) << "wrong plains climate sample";
    EXPECT_EQ(tints.Grass("fixture:roofed_forest"), TintRgb(0x507932)) << "wrong dark forest shading";
    EXPECT_EQ(tints.Grass("fixture:cherry_grove"), TintRgb(0xb6db61)) << "wrong explicit grass color";
    EXPECT_EQ(tints.Grass("fixture:ice_plains"), TintRgb(0xffffff)) << "white map sample was replaced";
    EXPECT_EQ(tints.Grass("fixture:swampland", 0, 0), TintRgb(0x6a7039)) << "wrong swamp color at origin";
    EXPECT_EQ(tints.Grass("fixture:swampland", -10, -10), TintRgb(0x4c763c))
        << "wrong swamp color at negative coordinates";
}

TEST_F(GrassBiomeTest, PlantsAndBlocksTakeTheBiomeTint) {
    Level level;
    level.EnsureChunk(0, 0);
    level.SetBlock(4, 0, 4, grass);
    level.SetBlock(8, 0, 8, shortGrass);
    level.SetBlock(12, 0, 12, tallLower);
    level.SetBlock(12, 1, 12, tallUpper);
    mesh.Begin();
    BuildChunkMesh(level, {0, 0}, mesh, &blocks, &tints);
    mesh.End();
    const auto& held = ground().carriedFaces;
    EXPECT_EQ(held[0], ground().bottom) << "carried grass must use its own top and sides with dirt below";
    EXPECT_TRUE(held[1]);
    EXPECT_NE(held[1], ground().top);
    EXPECT_NE(held[2], ground().side);
    EXPECT_EQ(held[2], held[3]) << "inconsistent carried sides";
    EXPECT_EQ(held[3], held[4]);
    EXPECT_EQ(held[4], held[5]);
    std::vector<uint8_t> sidePixels;
    EXPECT_TRUE(blocks.TilePixels(held[2], sidePixels))
        << "carried overlay should use the pack colour without modifying the terrain mask";
    ASSERT_GE(sidePixels.size(), 4);
    EXPECT_EQ(sidePixels[0], 0);
    EXPECT_EQ(sidePixels[1], 205);
    EXPECT_EQ(sidePixels[2], 0);
    EXPECT_EQ(sidePixels[3], 255);
    const auto cube = BlockGeometry::CarriedCube(held);
    ASSERT_EQ(cube.size(), 6) << "missing held cube faces";
    for (size_t i = 0; i < cube.size(); ++i) {
        EXPECT_EQ(cube[i].tile, held[i]) << "wrong held face";
        EXPECT_EQ(cube[i].dir, i);
        EXPECT_EQ(cube[i].tint, -1);
    }
    EXPECT_TRUE(BlockGeometry::CarriedCube({1, 2, 0, 4, 5, 6}).empty()) << "partial cube must use fallback";
    EXPECT_TRUE(HasQuads(mesh, 4, 0, 4, ground().top, 0x92bc58, 1)) << "wrong tint on grass block top";
    EXPECT_TRUE(HasQuads(mesh, 4, 0, 4, ground().overlayTile, 0x92bc58, 4))
        << "wrong tint on grass side overlay";
    EXPECT_TRUE(HasQuads(mesh, 4, 0, 4, ground().side, 0xffffff, 4)) << "grass side dirt took the biome tint";
    EXPECT_TRUE(HasQuads(mesh, 4, 0, 4, ground().bottom, 0xffffff, 1))
        << "grass block bottom took the biome tint";
    EXPECT_TRUE(HasQuads(mesh, 8, 0, 8, blocks.Look(shortGrass).side, 0x92bc58, 2))
        << "wrong short grass tint";
    EXPECT_EQ(tall().side, tall().bottom) << "wrong tall grass lower half";
    EXPECT_GT(tall().bottom, 0);
    EXPECT_TRUE(HasQuads(mesh, 12, 0, 12, tall().bottom, 0x92bc58, 2));
    EXPECT_GT(tall().top, 0) << "wrong tall grass upper half";
    EXPECT_TRUE(HasQuads(mesh, 12, 1, 12, tall().top, 0x92bc58, 2));
}

TEST_F(GrassBiomeTest, SwampsHaveTwoColors) {
    Level swamp;
    biomes.fill(6);
    for (int cx : {-1, 0, 1})
        for (int cz : {-1, 0, 1}) {
            swamp.EnsureChunk(cx, cz);
            for (int sy : {-1, 0, 1})
                swamp.SetBiomeSubChunk(cx, cz, sy, biomes.data());
        }
    swamp.SetBlock(0, 0, 0, shortGrass);
    swamp.SetBlock(12, 0, 12, shortGrass);
    mesh.Begin();
    BuildChunkMesh(swamp, {0, 0}, mesh, &blocks, &tints);
    mesh.End();
    EXPECT_TRUE(HasQuads(mesh, 0, 0, 0, blocks.Look(shortGrass).side, 0x6a7039, 2))
        << "wrong light swamp grass mesh";
    EXPECT_TRUE(HasQuads(mesh, 12, 0, 12, blocks.Look(shortGrass).side, 0x4c763c, 2))
        << "wrong dark swamp grass mesh";
}

TEST_F(GrassBiomeTest, BlendsAcrossChunkBorders) {
    Level border;
    border.EnsureChunk(-1, 0);
    border.SetBlock(-5, 4, 8, shortGrass);
    border.SetBlock(-1, 4, 8, shortGrass);
    border.SetBlock(-4, 4, 4, grass);
    border.SetBlock(-4, 4, 12, tallLower);
    border.SetBlock(-4, 5, 12, tallUpper);
    biomes.fill(192);
    for (int cz : {-1, 0, 1}) {
        border.EnsureChunk(0, cz);
        for (int sy : {-1, 0, 1})
            border.SetBiomeSubChunk(0, cz, sy, biomes.data());
    }
    mesh.Begin();
    BuildChunkMesh(border, {-1, 0}, mesh, &blocks, &tints);
    mesh.End();
    EXPECT_TRUE(HasQuads(mesh, -5, 4, 8, blocks.Look(shortGrass).side, 0x9bc45a, 2))
        << "grass tint omitted the four-block grid sample at the chunk boundary";
    EXPECT_TRUE(HasQuads(mesh, -1, 4, 8, blocks.Look(shortGrass).side, 0xa7ce5d, 2))
        << "grass tint used the wrong weights across the chunk boundary";
    EXPECT_TRUE(HasQuads(mesh, -4, 4, 4, ground().top, 0x9ec65b, 1))
        << "grass block top skipped the three-dimensional blend";
    EXPECT_TRUE(HasQuads(mesh, -4, 4, 12, tall().bottom, 0x9ec65b, 2))
        << "tall grass halves used the wrong height for the blend";
    EXPECT_TRUE(HasQuads(mesh, -4, 5, 12, tall().top, 0x9dc65b, 2));
}

TEST_F(GrassBiomeTest, SamplesTheGridAroundTheSubchunkCentre) {
    Level snap;
    snap.EnsureChunk(0, 0);
    snap.SetBlock(5, 4, 8, shortGrass);
    biomes.fill(1);
    std::fill_n(biomes.begin(), 4 * 256, 192);
    for (int cz : {0, 1}) {
        snap.EnsureChunk(0, cz);
        for (int sy : {-1, 0, 1})
            snap.SetBiomeSubChunk(0, cz, sy, biomes.data());
    }
    mesh.Begin();
    BuildChunkMesh(snap, {0, 0}, mesh, &blocks, &tints);
    mesh.End();
    EXPECT_TRUE(HasQuads(mesh, 5, 4, 8, blocks.Look(shortGrass).side, 0x9bc45a, 2))
        << "grass blend floored the negative offset from the subchunk center";
}

TEST_F(GrassBiomeTest, BlendsTheFourMostFrequentBiomes) {
    Level dominant;
    dominant.EnsureChunk(0, 0);
    dominant.SetBlock(8, 0, 8, shortGrass);
    std::array<uint8_t, 4096> lower;
    lower.fill(1);
    biomes.fill(1);
    // At the grid point, cherry replaces ice plains in the frequency heap.
    const std::array<uint8_t, 27> ids{1,  1,  1,  1,  12, 12, 12,  12,  6,   6,   6,   6,   6,  29,
                                      29, 29, 29, 29, 29, 29, 192, 192, 192, 192, 192, 192, 192};
    size_t i = 0;
    for (int z : {4, 8, 12})
        for (int y : {-4, 0, 4})
            for (int x : {4, 8, 12})
                (y < 0 ? lower : biomes)[x * 256 + z * 16 + (y & 15)] = ids[i++];
    dominant.SetBiomeSubChunk(0, 0, -1, lower.data());
    dominant.SetBiomeSubChunk(0, 0, 0, biomes.data());
    mesh.Begin();
    BuildChunkMesh(dominant, {0, 0}, mesh, &blocks, &tints);
    mesh.End();
    EXPECT_TRUE(HasQuads(mesh, 8, 0, 8, blocks.Look(shortGrass).side, 0x6d893e, 2))
        << "grass blend used the wrong four dominant biome frequencies";
}

TEST_F(GrassBiomeTest, BiomeUpdatesAboveRebuildTheMesh) {
    Level vertical;
    for (int cx : {0, 1})
        for (int cz : {0, 1})
            vertical.EnsureChunk(cx, cz);
    vertical.SetBlock(8, -12, 8, shortGrass);
    vertical.SetBlock(8, 15, 8, shortGrass);
    MeshReuse reuse;
    auto oldMesh = std::make_shared<Tessellator>();
    oldMesh->Begin();
    BuildChunkMesh(vertical, {0, 0}, *oldMesh, &blocks, &tints, &reuse);
    oldMesh->End();
    EXPECT_TRUE(HasQuads(*oldMesh, 8, 15, 8, blocks.Look(shortGrass).side, 0x92bc58, 2))
        << "wrong grass tint before a vertical biome update";
    reuse.mesh = oldMesh;
    biomes.fill(1);
    for (int x = 0; x < 16; ++x)
        for (int z = 0; z < 16; ++z)
            for (int y = 4; y < 8; ++y)
                biomes[x * 256 + z * 16 + y] = 192;
    for (int cx : {0, 1})
        for (int cz : {0, 1})
            vertical.SetBiomeSubChunk(cx, cz, 1, biomes.data());
    mesh.Begin();
    BuildChunkMesh(vertical, {0, 0}, mesh, &blocks, &tints, &reuse);
    mesh.End();
    EXPECT_EQ(reuse.rebuilt, 1) << "grass reused a stale mesh after a biome update above the subchunk";
    EXPECT_EQ(reuse.copied, 1);
    EXPECT_TRUE(HasQuads(mesh, 8, 15, 8, blocks.Look(shortGrass).side, 0x9bc45a, 2));
    EXPECT_TRUE(HasQuads(mesh, 8, -12, 8, blocks.Look(shortGrass).side, 0x92bc58, 2))
        << "vertical biome update changed grass in an unaffected subchunk";
}

TEST_F(GrassBiomeTest, PacksReplaceTheGrassMap) {
    BiomeTints serverTints;
    EXPECT_TRUE(serverTints.EnsureLoaded(rp, true)) << "server-pack biomes selected the stock grass blend";
    EXPECT_FALSE(serverTints.UsesVanillaGrassBlend());

    Fixture::Write(fixture.root / "packs/Override/biomes/swampland.client_biome.json", R"({
        "minecraft:client_biome":{"description":{"identifier":"fixture:swampland"},
        "components":{"minecraft:grass_appearance":{"color":{"color_map":"grass"}}}}})");
    EXPECT_TRUE(TexturePack::Instance().Open((fixture.root / "packs").string(), "Override", error))
        << "grass override pack did not load";
    BiomeTints overrideTints;
    EXPECT_TRUE(overrideTints.EnsureLoaded(rp)) << "grass override biome did not load";
    EXPECT_EQ(overrideTints.Grass("fixture:swampland", 0, 0), TintRgb(0x92bc58))
        << "the regular grass map did not replace the swamp map";
    EXPECT_FALSE(overrideTints.GrassVariesWithPosition("fixture:swampland"));
    Level packBorder;
    packBorder.EnsureChunk(0, 0);
    packBorder.SetBlock(15, 0, 8, shortGrass);
    packBorder.EnsureChunk(1, 0);
    biomes.fill(1);
    for (int z = 0; z < 16; ++z)
        biomes[256 + z * 16] = 192;
    packBorder.SetBiomeSubChunk(1, 0, 0, biomes.data());
    mesh.Begin();
    BuildChunkMesh(packBorder, {0, 0}, mesh, &blocks, &overrideTints);
    mesh.End();
    EXPECT_TRUE(HasQuads(mesh, 15, 0, 8, blocks.Look(shortGrass).side, 0x99c25a, 2))
        << "custom pack grass lost the second biome column across the chunk edge";
}

TEST_F(GrassBiomeTest, JavaPacksKeepTheirOwnSides) {
    // Java packs use independent side and tint-mask images. Exercise the full
    // pack resolver, atlas build and shared mesher, not just the path aliases.
    const auto packs = fixture.root / "packs";
    const auto legacy = packs / "LegacyGrass/assets/minecraft/textures/blocks";
    const auto modern = packs / "ModernGrass/assets/minecraft/textures/block";
    const auto baseOnly = packs / "BaseGrass/assets/minecraft/textures/block";
    const auto overlayOnly = packs / "OverlayGrass/assets/minecraft/textures/block";
    const auto native = packs / "NativeGrass/textures/blocks";
    const auto basePixel = [](int, int y) {
        return y < 3 ? 0xff358c24u : 0xff9b6532u;
    };
    Fixture::TextureAt(legacy / "grass_side.png", 16, basePixel);
    Fixture::TextureAt(legacy / "grass_side_overlay.png", 16, [](int, int y) {
        return y < 3 ? 0xffb0b0b0u : 0u;
    });
    Fixture::TextureAt(modern / "grass_block_side.png", 16, basePixel);
    Fixture::TextureAt(modern / "grass_block_side_overlay.png", 32, [](int x, int y) {
        return y < 8 && x < 16 ? 0xff808080u : 0u;
    });
    Fixture::TextureAt(baseOnly / "grass_block_side.png", 16, basePixel);
    Fixture::TextureAt(overlayOnly / "grass_block_side_overlay.png", 16, [](int, int) {
        return 0u;
    });
    Fixture::TextureAt(native / "grass_side.png", 16, [](int, int y) {
        return y < 4 ? 0xff777777u : 0x00835d3cu;
    });

    auto checkPack = [&](const std::vector<std::string>& names, int expectedPx, uint32_t expectedBase,
                         uint32_t expectedOverlay, bool transparentMask, bool checkBetterGrass) {
        EXPECT_TRUE(TexturePack::Instance().OpenStack(packs.string(), names, error))
            << "Java grass pack did not open";
        BlockLibrary packed;
        packed.SetTexturePack(true);
        EXPECT_EQ(packed.OwnTilePx(), expectedPx) << "grass overlay resolution not included in atlas size";
        ASSERT_TRUE(packed.EnsureLoaded((fixture.root / "perlin").string(), rp));
        const auto& look = packed.Look(grass);
        std::vector<uint8_t> base, overlay;
        EXPECT_GT(look.overlayTile, 0) << "Java grass side lost its independent untinted base or tint layer";
        EXPECT_GT(look.overlayFrac, 0);
        EXPECT_FALSE(look.tintSide);
        EXPECT_TRUE(packed.TilePixels(look.side, base)) << "packed grass tiles missing";
        EXPECT_TRUE(packed.TilePixels(look.overlayTile, overlay));
        ASSERT_GE(base.size(), 4);
        ASSERT_GE(overlay.size(), 4);
        const auto pixel = [](const std::vector<uint8_t>& rgba, size_t i) {
            return (uint32_t(rgba[i + 3]) << 24) | (uint32_t(rgba[i]) << 16) | (uint32_t(rgba[i + 1]) << 8) |
                   uint32_t(rgba[i + 2]);
        };
        EXPECT_EQ(pixel(base, base.size() - 4), expectedBase) << "pack changed the untinted side dirt";
        EXPECT_EQ(pixel(overlay, 0), expectedOverlay) << "wrong grass overlay selected from pack stack";
        EXPECT_EQ(overlay.back(), 0) << "grass overlay alpha was lost";
        EXPECT_FALSE(packed.AlphaOf(look.side).holes) << "grass base became transparent";
        if (transparentMask) {
            for (size_t i = 3; i < overlay.size(); i += 4)
                ASSERT_EQ(overlay[i], 0);
        }
        Level single;
        single.EnsureChunk(0, 0);
        single.SetBlock(4, 0, 4, grass);
        mesh.Begin();
        BuildChunkMesh(single, {0, 0}, mesh, &packed, &tints);
        mesh.End();
        EXPECT_TRUE(HasQuads(mesh, 4, 0, 4, look.side, 0xffffff, 4)) << "packed side base got a biome tint";
        EXPECT_TRUE(HasQuads(mesh, 4, 0, 4, look.overlayTile, 0x92bc58, 4))
            << "packed grass overlay lost its biome tint";
        if (checkBetterGrass) {
            packed.SetBetterGrass(1);
            mesh.Begin();
            BuildChunkMesh(single, {0, 0}, mesh, &packed, &tints);
            mesh.End();
            EXPECT_TRUE(HasQuads(mesh, 4, 0, 4, look.top, 0x92bc58, 5))
                << "Better Grass failed with Java textures";
            EXPECT_TRUE(HasQuads(mesh, 4, 0, 4, look.overlayTile, 0x92bc58, 0))
                << "Better Grass left side overlays";
            mesh.Begin();
            BuildChunkMesh(single, {0, 0}, mesh, &packed, &tints, nullptr, TerrainLighting::BedrockStyle);
            mesh.End();
            EXPECT_TRUE(HasQuads(mesh, 4, 0, 4, look.side, 0xffffff, 0))
                << "Better Grass must also replace the dirt side in Bedrock style";
            packed.SetBetterGrass(0);
            mesh.Begin();
            BuildChunkMesh(single, {0, 0}, mesh, &packed, &tints, nullptr, TerrainLighting::BedrockStyle);
            mesh.End();
            EXPECT_TRUE(HasQuads(mesh, 4, 0, 4, look.side, 0xffffff, 4))
                << "disabling Better Grass restores the dirt side in Bedrock style";
        }
    };
    checkPack({"LegacyGrass"}, 16, 0xff9b6532, 0xffb0b0b0, false, true);
    checkPack({"ModernGrass"}, 32, 0xff9b6532, 0xff808080, false, true);
    checkPack({"BaseGrass"}, 16, 0xff9b6532, 0xffcdcdcd, false, true);
    checkPack({"BaseGrass", "LegacyGrass"}, 16, 0xff9b6532, 0xffb0b0b0, false, false);
    checkPack({"OverlayGrass", "LegacyGrass"}, 16, 0xff9b6532, 0, true, true);
    checkPack({"OverlayGrass"}, 16, 0xff835d3c, 0, true, false);
    checkPack({"NativeGrass", "LegacyGrass"}, 16, 0xff835d3c, 0xff777777, false, false);
}

TEST_F(GrassBiomeTest, BedrockStyleUsesTheClientBiome) {
    const std::string cherry = "minecraft:cherry_grove";

    // Test the actual vanilla registry, rather than the synthetic Bedrock
    // blend fixture above. A bush and short grass share the Java biome tint.
    TexturePack::Instance().Close();
    Fixture::Write(fixture.root / "metadata/vanilladata_modules/mojang-biomes.json", R"({"data_items":[
        {"id":1,"name":"minecraft:plains"}, {"id":192,"name":"minecraft:cherry_grove"}]})");
    Fixture::Write(fixture.rp / "biomes/cherry_grove.client_biome.json", R"({"minecraft:client_biome":{
        "description":{"identifier":"minecraft:cherry_grove"},
        "components":{"minecraft:grass_appearance":{"color":"#448822"},
                      "minecraft:foliage_appearance":{"color":"#338822"},
                      "minecraft:water_appearance":{"surface_color":"#2266ff","surface_opacity":0.4},
                      "minecraft:sky_color":{"sky_color":"#66aaff"},
                      "minecraft:fog_appearance":{"fog_identifier":"fixture:mist"}}}})");
    BiomeTints javaTints;
    EXPECT_TRUE(javaTints.EnsureLoaded(rp)) << "Java biome blending not selected";
    EXPECT_FALSE(javaTints.UsesVanillaGrassBlend());
    Level javaLevel;
    javaLevel.EnsureChunk(0, 0);
    javaLevel.SetBlock(4, 0, 4, shortGrass);
    javaLevel.SetBlock(8, 0, 8, id("minecraft:bush"));
    biomes.fill(192);
    javaLevel.SetBiomeSubChunk(0, 0, 0, biomes.data());
    javaLevel.SetBiomeSubChunk(0, 0, -1, biomes.data());
    mesh.Begin();
    BuildChunkMesh(javaLevel, {0, 0}, mesh, &blocks, &javaTints);
    mesh.End();
    EXPECT_TRUE(HasQuads(mesh, 4, 0, 4, -1, 0xb6db61, 2)) << "short grass lacks Java cherry tint";
    EXPECT_TRUE(HasQuads(mesh, 8, 0, 8, -1, 0xb6db61, 2)) << "bush lacks Java cherry tint";

    const auto* appearance = javaTints.Appearance(cherry);
    ASSERT_TRUE(appearance) << "client biome sky and fog are available to the Bedrock profile";
    EXPECT_EQ(appearance->sky, TintRgb(0x66aaff));
    EXPECT_EQ(appearance->fog, "fixture:mist");
    Fixture::Write(fixture.rp / "fogs/mist.json", R"({"minecraft:fog_settings":{
        "description":{"identifier":"fixture:mist"},"distance":{
          "air":{"fog_start":0.1,"fog_end":0.9,"render_distance_type":"render","fog_color":"#ff0000"},
          "weather":{"fog_start":2,"fog_end":16,"render_distance_type":"fixed"},
          "water":{"fog_end":12},"lava":{"fog_end":1},"lava_resistance":{"fog_end":4},
          "powder_snow":{"fog_end":3}}}})");
    Fixture::Write(fixture.rp / "fogs/server.json", R"({"minecraft:fog_settings":{
        "description":{"identifier":"fixture:server"},"distance":{"air":{"fog_color":"#00ff00"}}}})");
    FogDefs fogs;
    fogs.Configure({rp});
    const std::vector<std::string> mist{appearance ? appearance->fog : ""};
    const auto air = fogs.Resolve(mist, FogType::Air);
    const auto rain = fogs.Resolve(mist, FogType::Weather);
    EXPECT_TRUE(air.relative) << "wrong biome air fog";
    EXPECT_EQ(air.end, 0.9f);
    EXPECT_EQ(air.color, glm::vec3(1, 0, 0));
    EXPECT_FALSE(rain.relative) << "weather did not override biome air distances";
    EXPECT_EQ(rain.start, 2);
    EXPECT_EQ(rain.end, 16);
    EXPECT_EQ(rain.color, air.color);
    const auto camera = fogs.Resolve({"fixture:server"}, FogType::Air, air);
    EXPECT_TRUE(camera.relative) << "camera fog lost inherited biome distances";
    EXPECT_EQ(camera.end, air.end);
    EXPECT_EQ(camera.color, glm::vec3(0, 1, 0));
    EXPECT_EQ(fogs.Resolve(mist, FogType::Lava).end, 1) << "wrong fluid or powder snow fog";
    EXPECT_EQ(fogs.Resolve(mist, FogType::LavaResistance).end, 4);
    EXPECT_EQ(fogs.Resolve(mist, FogType::Water).end, 12);
    EXPECT_EQ(fogs.Resolve(mist, FogType::PowderSnow).end, 3);
    EXPECT_EQ(javaTints.Water(cherry), TintRgb(0x2266ff)) << "water uses the biome surface color and opacity";
    EXPECT_EQ(javaTints.WaterOpacity(cherry), 0.4f);
    EXPECT_EQ(javaTints.Foliage(cherry, true), TintRgb(0x338822))
        << "Bedrock foliage ignores Java tint tables";
    mesh.Begin();
    BuildChunkMesh(javaLevel, {0, 0}, mesh, &blocks, &javaTints, nullptr, TerrainLighting::BedrockStyle);
    mesh.End();
    EXPECT_TRUE(HasQuads(mesh, 4, 0, 4, -1, 0x448822, 2)) << "Bedrock style uses the client biome grass tint";
    const auto closeEnough = [](float a, float b) {
        return std::abs(a - b) < 0.00001f;
    };
    const auto checkCross = [&](int x, int y, int z, float cx, float bottom, float cz, int tile) {
        int count = 0;
        for (size_t i = 0; i < mesh.Quads().size(); ++i) {
            const auto& q = mesh.Quads()[i];
            if (q.bx != x || q.by != y || q.bz != z)
                continue;
            ++count;
            for (int k = 0; k < 4; ++k) {
                const auto& v = mesh.Vertices()[4 * i + k];
                EXPECT_TRUE(closeEnough(std::abs(v.x - cx), 0.45f)) << "wrong Bedrock plant vertex";
                EXPECT_TRUE(closeEnough(std::abs(v.z - cz), 0.45f));
                EXPECT_TRUE(closeEnough(v.y, bottom) || closeEnough(v.y, bottom + 1));
                EXPECT_EQ(static_cast<int>(v.light >> 16), tile) << "wrong Bedrock plant texture";
            }
        }
        EXPECT_EQ(count, 2) << "expected two Bedrock crossed planes";
    };
    checkCross(4, 0, 4, 4.3833333f, -0.20916667f, 4.6166667f, blocks.Look(shortGrass).side);
    javaLevel.SetBlock(12, 0, 12, tallLower);
    javaLevel.SetBlock(12, 1, 12, tallUpper);
    mesh.Begin();
    BuildChunkMesh(javaLevel, {0, 0}, mesh, &blocks, &javaTints, nullptr,
                   TerrainLighting::BedrockStyleJavaLighting);
    mesh.End();
    checkCross(12, 0, 12, 12.75f, 0, 12.35f, tall().bottom);
    checkCross(12, 1, 12, 12.75f, 1, 12.35f, tall().top);
    using namespace mesh_detail;
    const auto flower = BedrockPlantOffset(BedrockPlant("minecraft:poppy"), 4, 0, 4);
    EXPECT_TRUE(closeEnough(flower.x, -0.11666667f)) << "flowers should only shift horizontally";
    EXPECT_TRUE(closeEnough(flower.z, 0.11666667f));
    EXPECT_EQ(flower.y, 0);
    const auto fern = BedrockPlantOffset(BedrockPlant("minecraft:fern"), -5, 4, 8);
    EXPECT_TRUE(closeEnough(fern.x, -0.01666667f)) << "wrong fern offset at negative coordinates";
    EXPECT_TRUE(closeEnough(fern.y, -0.05333333f));
    EXPECT_TRUE(closeEnough(fern.z, -0.25f));
    EXPECT_EQ(BedrockPlant("fixture:short_grass"), PlantPlacement::None) << "custom plant was overridden";
    EXPECT_EQ(javaTints.Grass(cherry), TintRgb(0xb6db61)) << "Bedrock meshing leaves the Java palette intact";
}

TEST(FogFiles, FollowTheFilesOfThePacks) {
    const perlin::test::TempDirectory temporary;
    const auto write = [&](const char* path, int end) {
        Fixture::Write(temporary.Path() / path,
                       R"({"minecraft:fog_settings":{"description":{"identifier":"a:)" +
                           fs::path(path).stem().string() + R"("},"distance":{"air":{"fog_end":)" +
                           std::to_string(end) + "}}}}");
    };
    const std::string base = (temporary.Path() / "base").string();
    const std::string server = (temporary.Path() / "server").string();
    write("base/fogs/plains.json", 10);
    write("server/fogs/plains.json", 20);

    FogDefs fogs;
    fogs.Configure({base});
    EXPECT_EQ(fogs.Resolve({"a:plains"}, FogType::Air).end, 10);
    EXPECT_FALSE(fogs.Has("a:desert"));

    fs::last_write_time(temporary.Path() / "base/fogs",
                        fs::file_time_type::clock::now() - std::chrono::hours(1));
    fogs.Configure({base, server});
    EXPECT_EQ(fogs.Resolve({"a:plains"}, FogType::Air).end, 20);
    fogs.Configure({base});
    EXPECT_EQ(fogs.Resolve({"a:plains"}, FogType::Air).end, 10);

    write("base/fogs/desert.json", 30);
    fogs.Configure({base});
    EXPECT_EQ(fogs.Resolve({"a:desert"}, FogType::Air).end, 30);
    fogs.Configure({});
    EXPECT_FALSE(fogs.Has("a:plains"));
}
