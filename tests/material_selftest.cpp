#include "client/systems/entity/Materials.hpp"
#include "client/systems/gfx/MaterialDb.hpp"

#include <gtest/gtest.h>
#include <filesystem>
#include <fstream>

namespace {

    const char* kSample = R"MAT({
  "materials": {
    "version": "1.0.0",
    "base": {
      "+defines": [ "A", "B" ],
      "+states": [ "Blending", "DisableDepthWrite" ],
      "blendSrc": "SourceAlpha",
      "blendDst": "OneMinusSrcAlpha",
      "depthFunc": "Always",
      "vertexShader": "shaders/x.vertex",
      "vertexFields": [ { "field": "Position" }, { "field": "UV0" } ],
      "+samplerStates": [ { "samplerIndex": 0, "textureFilter": "Point" } ],
      "variants": [
        { "skinning": { "+defines": [ "USE_SKINNING" ], "+states": [ "DisableCulling" ], "vertexFields": [ { "field": "Position" }, { "field": "BoneId0" }, { "field": "UV0" } ] } }
      ]
    },
    "child:base": {
      "-defines": [ "A" ],
      "-states": [ "DisableDepthWrite" ],
      "blendDst": "One",
      "frontFace": { "stencilFunc": "Equal", "stencilPassOp": "Replace" },
      "+states": [ "EnableStencilTest" ],
      "stencilRef": 2
    },
    "grand:child": { "+defines": [ "C" ], "primitiveMode": "Line" },
    "late:missing_parent": { "+defines": [ "Z" ] }
  }
})MAT";

    const char* kUnwrapped = R"MAT({
  "sun_like": { "states": [ "Blending" ], "blendSrc": "SourceAlpha", "blendDst": "One" }
})MAT";
}

TEST(Material, ParsesInheritanceAndVariants) {
    using namespace perlin;
    material::Db db;
    db.AddText(kSample, {});
    db.AddText(kUnwrapped, {"FANCY"});
    db.Resolve();

    const material::Def* base = db.Find("base");
    ASSERT_TRUE(base);
    EXPECT_TRUE(base->Define("A"));
    EXPECT_TRUE(base->Define("B"));
    EXPECT_TRUE(base->Blending());
    EXPECT_FALSE(base->DepthWrite());
    EXPECT_EQ(base->depthFunc, DepthFunc::Always);
    EXPECT_EQ(base->samplers.size(), 1);
    const material::Def* child = db.Find("child");
    ASSERT_TRUE(child) << "child overrides";
    EXPECT_FALSE(child->Define("A"));
    EXPECT_TRUE(child->Define("B"));
    EXPECT_TRUE(child->DepthWrite());
    EXPECT_EQ(child->blendDst, BlendFactor::One);
    EXPECT_EQ(child->blendSrc, BlendFactor::SrcAlpha);
    EXPECT_TRUE(child->stencil.enabled);
    EXPECT_EQ(child->stencil.ref, 2);
    EXPECT_EQ(child->stencil.func, StencilFunc::Equal);
    EXPECT_EQ(child->stencil.passOp, StencilOp::Replace);
    const material::Def* grand = db.Find("grand");
    ASSERT_TRUE(grand);
    EXPECT_TRUE(grand->Define("C"));
    EXPECT_TRUE(grand->Define("B"));
    EXPECT_EQ(grand->primitive, "Line");
    EXPECT_EQ(grand->vertexShader, "shaders/x.vertex");
    const material::Def* skinned = db.Variant("child", "skinning");
    ASSERT_TRUE(skinned);
    EXPECT_TRUE(skinned->Define("USE_SKINNING"));
    EXPECT_TRUE(skinned->NoCull());
    EXPECT_EQ(skinned->vertexFields.size(), 3);
    const material::Def* baseVariant = db.Variant("base", "skinning");
    ASSERT_TRUE(baseVariant);
    EXPECT_TRUE(baseVariant->Define("USE_SKINNING"));
    EXPECT_TRUE(baseVariant->NoCull());
    const material::Def* unwrapped = db.Find("sun_like");
    ASSERT_TRUE(unwrapped) << "unwrapped file and list defines";
    EXPECT_TRUE(unwrapped->Define("FANCY"));
    EXPECT_EQ(unwrapped->blendDst, BlendFactor::One);
    EXPECT_TRUE(db.Find("late")) << "unknown parent tolerated";
    EXPECT_TRUE(db.Find("late")->Define("Z"));
}

TEST(Material, BuiltinMaterials) {
    using namespace perlin;

    material::Db empty;
    empty.Load(material::Mode::Fancy, "");
    empty.Resolve();
    empty.InstallBuiltins();
    const material::Def* clouds = empty.Find("clouds");
    ASSERT_TRUE(clouds) << "builtin fancy clouds";
    EXPECT_TRUE(clouds->Blending());
    EXPECT_FALSE(clouds->AlphaWrite());
    material::Db sad;
    sad.Load(material::Mode::Sad, "");
    sad.Resolve();
    sad.InstallBuiltins();
    EXPECT_TRUE(sad.Find("clouds")) << "builtin fast clouds";
    EXPECT_FALSE(sad.Find("clouds")->Blending());
    const material::Def* crack = empty.Find("cracks_overlay");
    ASSERT_TRUE(crack) << "builtin cracks";
    EXPECT_EQ(crack->blendSrc, BlendFactor::DstColor);
    EXPECT_EQ(crack->blendDst, BlendFactor::Zero);
    const material::Def* stars = empty.Find("stars");
    ASSERT_TRUE(stars) << "builtin stars";
    EXPECT_EQ(stars->blendSrc, BlendFactor::InvDstColor);
    const material::Def* add = empty.Find("particles_add");
    ASSERT_TRUE(add) << "builtin particles add";
    EXPECT_EQ(add->blendDst, BlendFactor::One);
    EXPECT_FALSE(add->DepthWrite());

    const material::Def* terrain = empty.Find("terrain_opaque");
    ASSERT_TRUE(terrain) << "terrain references upstream shader pass";
    EXPECT_EQ(terrain->sourceFamily, "RenderChunk");
    EXPECT_EQ(terrain->sourcePass, "Opaque");
    EXPECT_EQ(terrain->vertexShader, "materials/RenderChunk/Opaque.Vertex.glsl");
    const material::Def* cutout = empty.Find("RenderChunk.AlphaTest");
    ASSERT_TRUE(cutout) << "upstream pass lookup is case insensitive";
    EXPECT_TRUE(cutout->Define("ALPHA_TEST"));
    const material::Def* depthOnly = empty.Find("RenderChunk.DepthOnlyOpaque");
    ASSERT_TRUE(depthOnly) << "upstream depth-only pass";
    EXPECT_FALSE(depthOnly->ColorWrite());
    EXPECT_FALSE(depthOnly->AlphaWrite());
    EXPECT_TRUE(depthOnly->DepthWrite());
    const material::Def* sheep = empty.Find("sheep");
    ASSERT_TRUE(sheep) << "upstream color mask pass";
    EXPECT_EQ(sheep->sourceFamily, "Entity");
    EXPECT_TRUE(entity::InfoFromDef(*sheep).colorMask);
    EXPECT_TRUE(entity::MaterialLibrary::Builtin("entity_glint").glint) << "fallback uses source glint pass";
    EXPECT_TRUE(entity::MaterialLibrary::Builtin("creeper").resolved)
        << "legacy entity alias resolves through upstream";
}

TEST(Material, MobMaterials) {
    using namespace perlin;
    using Info = entity::MaterialInfo;
    for (const char* mob :
         {"spider", "enderman", "phantom", "ghast", "magma_cube", "drowned", "blaze_head"}) {
        const Info m = entity::MaterialLibrary::Builtin(mob);
        EXPECT_EQ(m.blend, Info::Blend::AlphaTest)
            << "vanilla emissive_alpha mobs are lit cutouts with glowing eyes";
        EXPECT_EQ(m.emissive, 1);
        EXPECT_TRUE(m.noCull);
        EXPECT_TRUE(m.depthWrite);
    }
    for (const char* mob : {"spider_invisible", "enderman_invisible", "phantom_invisible"})
        EXPECT_EQ(entity::MaterialLibrary::Builtin(mob).emissive, 3)
            << "invisible variants draw only emissive texels";
    EXPECT_EQ(entity::MaterialLibrary::Builtin("blaze_body").emissive, 1) << "entity_emissive stays opaque";
    EXPECT_EQ(entity::MaterialLibrary::Builtin("blaze_body").blend, Info::Blend::Opaque);
    EXPECT_EQ(entity::MaterialLibrary::Builtin("cow").blend, Info::Blend::Opaque) << "plain entity is opaque";
    EXPECT_EQ(entity::MaterialLibrary::Builtin("cow").emissive, 0);
    EXPECT_EQ(entity::MaterialLibrary::Builtin("zombie").blend, Info::Blend::AlphaTest)
        << "entity_alphatest is a double sided cutout";
    EXPECT_TRUE(entity::MaterialLibrary::Builtin("zombie").noCull);
    EXPECT_EQ(entity::MaterialLibrary::Builtin("creaking_eyes").emissive, 2)
        << "emissive layers are fullbright overlays";
    EXPECT_EQ(entity::MaterialLibrary::Builtin("creaking_eyes").depthFunc, DepthFunc::Equal);
    EXPECT_FALSE(entity::MaterialLibrary::Builtin("creaking_eyes").colorMask);
    EXPECT_EQ(entity::MaterialLibrary::Builtin("warden_bioluminescent_layer").blend, Info::Blend::Alpha)
        << "warden glow layer blends";
    EXPECT_EQ(entity::MaterialLibrary::Builtin("warden_bioluminescent_layer").emissive, 2);
    EXPECT_EQ(entity::MaterialLibrary::Builtin("charged_creeper").blend, Info::Blend::Additive);
    EXPECT_TRUE(entity::MaterialLibrary::Builtin("cat").colorMask) << "change_color mobs use the color mask";
    EXPECT_TRUE(entity::MaterialLibrary::Builtin("wolf").colorMask);
}

TEST(Material, VanillaEntityMaterials) {
    using namespace perlin;
    material::Db vanilla;
    vanilla.Load(material::Mode::Fancy, "");
    vanilla.Resolve();
    vanilla.InstallBuiltins();
    const material::Def* spider = vanilla.Find("spider");
    ASSERT_TRUE(spider) << "spider maps to Entity.AlphaTestEmissive";
    EXPECT_EQ(spider->sourceFamily, "Entity");
    EXPECT_EQ(spider->sourcePass, "AlphaTestEmissive");
    EXPECT_FALSE(spider->Blending());
    const material::Def* invisible = vanilla.Find("enderman_invisible");
    ASSERT_TRUE(invisible) << "invisible maps to EmissiveOnly";
    EXPECT_EQ(invisible->sourcePass, "AlphaTestEmissiveOnly");
    vanilla.AddText(R"MAT({"materials":{"my_glow:spider":{"+states":["Blending"]}}})MAT", {});
    vanilla.Resolve();
    vanilla.InstallBuiltins();
    const material::Def* glow = vanilla.Find("my_glow");
    ASSERT_TRUE(glow) << "pack materials inherit builtin entity semantics";
    EXPECT_EQ(glow->sourcePass, "AlphaTestEmissive");
    EXPECT_TRUE(glow->Blending());
    EXPECT_EQ(entity::InfoFromDef(*glow).emissive, 1);
}

TEST(Material, AlphaCutoffs) {
    using namespace perlin;
    using Info = entity::MaterialInfo;
    {
        // Pack armor can leave a faint colour where the skin should show through.
        const Info armor = entity::MaterialLibrary::Builtin("entity_alphatest");
        const float faint = 127.0f / 255.0f, solid = 128.0f / 255.0f;
        EXPECT_GE(armor.AlphaCutoff(false, false, 1.0f), faint) << "Bedrock cuts texels below half alpha";
        EXPECT_LT(armor.AlphaCutoff(false, false, 1.0f), solid);
        EXPECT_GE(armor.AlphaCutoff(false, false, 0.3f), faint * 0.3f)
            << "a tint does not move the cutout, and a fully faded layer stays hidden";
        EXPECT_LT(armor.AlphaCutoff(false, false, 0.3f), solid * 0.3f);
        EXPECT_GT(armor.AlphaCutoff(false, false, 0.0f), 0.0f);
        EXPECT_EQ(armor.AlphaCutoff(true, false, 1.0f), 0.1f) << "Java keeps its lower cutout";
        EXPECT_EQ(entity::MaterialLibrary::Builtin("armor_leather").AlphaCutoff(false, false, 1.0f), 0.1f)
            << "dyed textures use alpha as the dye mask";
        const Info spider = entity::MaterialLibrary::Builtin("spider");
        EXPECT_LT(spider.AlphaCutoff(false, false, 1.0f), 1.0f / 255.0f)
            << "glowing textures use alpha as the glow";
        EXPECT_EQ(spider.AlphaCutoff(false, true, 1.0f), 0.1f);
        EXPECT_EQ(entity::MaterialLibrary::Builtin("cow").AlphaCutoff(false, false, 1.0f), 0.0f)
            << "opaque and blended materials are not cutouts";
        EXPECT_EQ(entity::MaterialLibrary::Builtin("slime_outer").AlphaCutoff(false, false, 1.0f), 0.01f);
    }
    EXPECT_EQ(entity::MaterialLibrary::Builtin("unknown_pack_material").blend,
              entity::MaterialInfo::Blend::AlphaTest)
        << "unknown entities have a source-backed cutout fallback";
}

TEST(Material, PacksExtendTheBuiltins) {
    using namespace perlin;

    material::Db empty;
    empty.Load(material::Mode::Fancy, "");
    empty.Resolve();
    empty.InstallBuiltins();
    const material::Def* add = empty.Find("particles_add");
    empty.AddText(R"MAT({"materials":{"pack_terrain:RenderChunk.Opaque":{"+states":["DisableCulling"]}}})MAT",
                  {});
    empty.Resolve();
    empty.InstallBuiltins();
    const material::Def* packTerrain = empty.Find("pack_terrain");
    ASSERT_TRUE(packTerrain) << "pack inherits upstream pass";
    EXPECT_EQ(packTerrain->sourceFamily, "RenderChunk");
    EXPECT_TRUE(packTerrain->NoCull());
    empty.AddText(R"MAT({"materials":{"terrain_opaque":{"+defines":["PACK_OVERRIDE"]}}})MAT", {});
    empty.Resolve();
    empty.InstallBuiltins();
    EXPECT_TRUE(empty.Find("terrain_opaque")->Define("PACK_OVERRIDE")) << "pack overrides source alias";
    add = empty.Find("particles_add");
}

TEST(Material, LoadsFromDisk) {
    using namespace perlin;

    material::Db empty;
    empty.Load(material::Mode::Fancy, "");
    empty.Resolve();
    empty.InstallBuiltins();
    const material::Def* add = empty.Find("particles_add");

    namespace fs = std::filesystem;
    const fs::path dir = fs::temp_directory_path() / "perlin_material_selftest";
    fs::create_directories(dir / "materials");
    {
        std::ofstream f(dir / "materials" / "entity.material");
        f << R"MAT({"materials":{"version":"1.0.0","entity_static":{"+defines":["X"]},"entity:entity_static":{"+defines":["USE_OVERLAY"]}}})MAT";
        std::ofstream g(dir / "materials" / "gameface.material");
        g << R"MAT({"materials":{"ST_Standard":{}}})MAT";
    }
    material::Db fromDisk;
    fromDisk.Load(material::Mode::Fancy, dir.string());
    fromDisk.Resolve();
    fromDisk.InstallBuiltins();
    const material::Def* entity = fromDisk.Find("entity");
    ASSERT_TRUE(entity) << "directory load with fancy define";
    EXPECT_TRUE(entity->Define("X"));
    EXPECT_TRUE(entity->Define("USE_OVERLAY"));
    EXPECT_TRUE(entity->Define("FANCY"));
    EXPECT_FALSE(fromDisk.Find("ST_Standard")) << "gameface skipped";
    EXPECT_NE(fromDisk.Find("clouds"), nullptr) << "builtins fill gaps";
    {
        perlin::entity::MaterialLibrary library;
        library.Load(dir.string(), material::Registry::Instance());
        using Blend = perlin::entity::MaterialInfo::Blend;
        EXPECT_EQ(library.Find("perlin_test_material").blend, Blend::AlphaTest)
            << "cache stores unknown material fallback";
        fs::create_directories(dir / "overlay" / "materials");
        {
            std::ofstream f(dir / "overlay" / "materials" / "entity.material");
            f << R"MAT({"materials":{"perlin_test_material:entity_alphatest":{"+states":["Blending"],"blendSrc":"SourceAlpha","blendDst":"One"}}})MAT";
        }
        library.AddDirectory((dir / "overlay").string());
        EXPECT_EQ(library.Find("perlin_test_material").blend, Blend::Additive)
            << "pack override invalidates material cache";
        EXPECT_EQ(library.Find("perlin_test_material").blend, Blend::Additive)
            << "repeated material lookup preserves blend";
        library.Load(dir.string(), material::Registry::Instance());
        EXPECT_EQ(library.Find("perlin_test_material").blend, Blend::AlphaTest)
            << "material reload invalidates cache";
    }
    fs::remove_all(dir);

    const entity::MaterialInfo info = entity::InfoFromDef(*add);
    EXPECT_EQ(info.blend, entity::MaterialInfo::Blend::Additive) << "info from def";
    EXPECT_EQ(info.emissive, 2);
    EXPECT_FALSE(info.depthWrite);
}
