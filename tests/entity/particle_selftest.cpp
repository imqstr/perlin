#include "client/systems/particle/BlockHitEvent.hpp"
#include "client/systems/particle/DataParticles.hpp"
#include "client/systems/gfx/Frustum.hpp"
#include "client/systems/particle/TerrainTile.hpp"
#include "../support/TempDirectory.hpp"

#include <gtest/gtest.h>
#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;

namespace {

    TEST(Particle, BedrockTotemComesFromItsOwnFile) {
        const char* pack = std::getenv("PERLIN_VANILLA_PACK");
        if (!pack)
            GTEST_SKIP() << "set PERLIN_VANILLA_PACK to the extracted vanilla resource pack";
        using namespace perlin::particle;
        DataParticles particles;
        particles.ConfigureNow({std::string(pack) + "/particles/totem.json"});
        ASSERT_TRUE(particles.Has("minecraft:totem_particle"));
        EXPECT_FALSE(particles.Has("minecraft:heart_particle")) << "the other effects of the pack stay out";

        const glm::dvec3 eyes(4, 70, -2);
        ASSERT_TRUE(particles.Spawn("minecraft:totem_particle", eyes));
        for (int i = 0; i < 12; ++i)
            particles.Update(0.02f, {});
        EXPECT_EQ(particles.Count(), 48);
        std::vector<CustomQuad> quads;
        particles.Collect({.position = eyes}, {}, quads);
        ASSERT_EQ(quads.size(), 48);
        for (const CustomQuad& q : quads) {
            // A speed of 10 to 35 blocks a second ends after 1 to 3.5 blocks of drag.
            EXPECT_LT(glm::distance(q.centre, eyes - glm::dvec3(0, 0.7, 0)), 3.8);
            EXPECT_NEAR(std::min(q.v0, q.v1), 88.0f / 128.0f, 0.001f);
            EXPECT_EQ(q.texture, "textures/particle/particles");
        }
        for (int i = 0; i < 80; ++i)
            particles.Update(0.05f, {});
        EXPECT_EQ(particles.Count(), 0) << "they live for 3 to 3.6 seconds";
    }

    TEST(Particle, TerrainTiles) {
        using perlin::particle::TerrainTileFor;
        using perlin::particle::DecodeBlockHit;
        for (int face = 0; face < 6; ++face) {
            const auto packed = DecodeBlockHit(2014, (face << 24) | 0xabcdef);
            const auto direct = DecodeBlockHit(3603 + face, -1456724);
            ASSERT_TRUE(packed) << "packed hit face and ID";
            EXPECT_EQ(packed->face, face);
            EXPECT_EQ(packed->runtimeId, 0xcdef);
            ASSERT_TRUE(direct) << "full hit runtime ID";
            EXPECT_EQ(direct->face, face);
            EXPECT_EQ(direct->runtimeId, -1456724);
        }
        EXPECT_FALSE(DecodeBlockHit(2014, 6 << 24)) << "reject invalid hit events";
        EXPECT_FALSE(DecodeBlockHit(2001, 0));
        perlin::BlockAppearance grass;
        grass.top = 10;
        grass.side = 11;
        grass.bottom = 12;
        grass.overlayTile = 13;
        grass.overlayFrac = 1.0f;
        EXPECT_EQ(TerrainTileFor(grass, 1, true).tile, 10) << "grass top face uses the top texture";
        EXPECT_TRUE(TerrainTileFor(grass, 1, true).tintable) << "grass top face takes the biome tint";
        for (int face : {2, 3, 4, 5}) {
            EXPECT_EQ(TerrainTileFor(grass, face, true).tile, 12) << "grass side face uses dirt";
            EXPECT_FALSE(TerrainTileFor(grass, face, true).tintable) << "grass side face is not tinted";
        }
        EXPECT_EQ(TerrainTileFor(grass, 0, true).tile, 12) << "grass bottom face uses dirt";
        EXPECT_FALSE(TerrainTileFor(grass, 0, true).tintable) << "grass bottom face is not tinted";
        EXPECT_EQ(TerrainTileFor(grass, -1, true).tile, 10) << "grass general texture stays the top";

        const auto debris = perlin::particle::BedrockTerrainTile(grass, true);
        EXPECT_EQ(debris.tile, 12) << "Bedrock grass uses the uncoloured dirt texture";
        EXPECT_FALSE(debris.tintable);

        perlin::BlockAppearance log;
        log.top = 20;
        log.side = 21;
        log.bottom = 22;
        EXPECT_EQ(TerrainTileFor(log, 1, false).tile, 20) << "log top face";
        EXPECT_EQ(TerrainTileFor(log, 0, false).tile, 22) << "log bottom face";
        EXPECT_EQ(TerrainTileFor(log, 2, false).tile, 21) << "log side face";
        EXPECT_EQ(TerrainTileFor(log, -1, false).tile, 21) << "log general texture is the side";

        perlin::BlockAppearance furnace;
        furnace.top = 30;
        furnace.side = 31;
        furnace.bottom = 30;
        furnace.sideTile[0] = 32;
        furnace.sideTile[3] = 33;
        EXPECT_EQ(TerrainTileFor(furnace, 5, false).tile, 32) << "east face uses its own texture";
        EXPECT_EQ(TerrainTileFor(furnace, 2, false).tile, 33) << "north face uses its own texture";
        EXPECT_EQ(TerrainTileFor(furnace, 3, false).tile, 31) << "south face falls back to the side";
        EXPECT_EQ(TerrainTileFor(furnace, 4, false).tile, 31) << "west face falls back to the side";

        perlin::BlockAppearance topOnly;
        topOnly.top = 40;
        EXPECT_EQ(TerrainTileFor(topOnly, 3, false).tile, 40) << "missing face texture falls back";
    }
}

class ParticleTest : public testing::Test {
protected:
    ParticleTest() {
        fs::create_directories(root / "particles");
        std::ofstream(root / "particles" / "burst.json") << R"({
  "format_version": "1.10.0",
  "particle_effect": {
    "description": {
      "identifier": "test:burst",
      "basic_render_parameters": {"material": "particles_blend", "texture": "textures/particle/test"}
    },
    "curves": {
      "variable.fade": {"type": "linear", "input": "variable.particle_age", "horizontal_range": "variable.particle_lifetime", "nodes": [1.0, 0.0]}
    },
    "components": {
      "minecraft:emitter_rate_instant": {"num_particles": 12},
      "minecraft:emitter_lifetime_once": {"active_time": 1},
      "minecraft:emitter_shape_sphere": {"radius": 0.5, "direction": "outwards"},
      "minecraft:particle_lifetime_expression": {"max_lifetime": 0.5},
      "minecraft:particle_initial_speed": 2,
      "minecraft:particle_motion_dynamic": {"linear_acceleration": [0, -4, 0], "linear_drag_coefficient": 0.5},
      "minecraft:particle_appearance_billboard": {
        "size": ["0.1 * variable.fade", 0.1],
        "facing_camera_mode": "lookat_xyz",
        "uv": {"texture_width": 64, "texture_height": 64, "flipbook": {"base_UV": [0, 0], "size_UV": [16, 16], "step_UV": [16, 0], "max_frame": 4, "stretch_to_lifetime": true, "loop": false}}
      },
      "minecraft:particle_appearance_tinting": {"color": ["1.0", "0.5", "0.25", "variable.fade"]}
    }
  }
})";
        std::ofstream(root / "particles" / "heart.json") << R"({
      "particle_effect":{"description":{"identifier":"minecraft:heart_particle"},
      "components":{"minecraft:emitter_rate_manual":{"max_particles":1},
        "minecraft:particle_lifetime_expression":{"max_lifetime":1},
        "minecraft:particle_appearance_billboard":{"size":[0.1,0.1]}}}})";
        std::ofstream(root / "particles" / "goo.json") << R"({
      "particle_effect":{"description":{"identifier":"minecraft:sulfur_cube_goo"},
      "components":{"minecraft:emitter_rate_instant":{"num_particles":2},
        "minecraft:emitter_lifetime_once":{"active_time":0},
        "minecraft:particle_lifetime_expression":{"max_lifetime":1},
        "minecraft:particle_appearance_billboard":{"size":[0.1,0.1]}}}})";
        std::ofstream(root / "particles" / "large.json") << R"({
      "particle_effect":{"description":{"identifier":"minecraft:large_explosion"},
      "components":{"minecraft:emitter_rate_instant":{"num_particles":1},
        "minecraft:emitter_lifetime_once":{},
        "minecraft:particle_lifetime_expression":{"max_lifetime":1},
        "minecraft:particle_appearance_billboard":{"size":[1,1]}}}})";
        std::ofstream(root / "particles" / "huge.json") << R"({
      "particle_effect":{"description":{"identifier":"minecraft:huge_explosion_emitter"},
      "components":{"minecraft:emitter_rate_steady":{"spawn_rate":20,"max_particles":50},
        "minecraft:emitter_lifetime_looping":{"active_time":0.1},
        "minecraft:particle_lifetime_expression":{"max_lifetime":1},
        "minecraft:particle_appearance_billboard":{"size":[1,1]}}}})";
        std::ofstream(root / "particles" / "puff.json") << R"({
      "particle_effect":{"description":{"identifier":"minecraft:explosion_particle"},
      "components":{"minecraft:emitter_initialization":{
          "creation_expression":"variable.velocity ?? { variable.velocity.x = 100.0; };"},
        "minecraft:emitter_rate_instant":{"num_particles":1},
        "minecraft:emitter_lifetime_once":{},
        "minecraft:particle_initial_speed":["variable.velocity.x * 10","variable.velocity.y * 10",
          "variable.velocity.z * 10"],
        "minecraft:particle_motion_dynamic":{},
        "minecraft:particle_lifetime_expression":{"max_lifetime":1},
        "minecraft:particle_appearance_billboard":{"size":[1,1]}}}})";
        WriteTinted("ash", R"({"gradient":{"0.0":["variable.color.r","variable.color.g * 0.5",0,0]},
            "interpolant":0})");
        WriteTinted("fade", R"({"gradient":{"0.0":["variable.color.r",0,0,1],
            "1.0":[0,0,"variable.color.r",1]},"interpolant":"0.5"})");
        WriteTinted(
            "grow", "[1,1,1,1]",
            R"("minecraft:particle_initialization":{"per_render_expression":"variable.size = 0.25;"},)",
            "variable.size");
    }
    void WriteTinted(const std::string& name, const std::string& color, const std::string& extra = "",
                     const std::string& size = "0.5") {
        std::ofstream(root / "particles" / (name + ".json"))
            << R"({"particle_effect":{"description":{"identifier":"test:)" << name
            << R"(","basic_render_parameters":{"material":"particles_alpha","texture":"t"}},"components":{
                "minecraft:emitter_rate_instant":{"num_particles":1},
                "minecraft:emitter_lifetime_once":{},
                "minecraft:particle_lifetime_expression":{"max_lifetime":1},
                "minecraft:particle_appearance_billboard":{"size":[")"
            << size << R"(",0.5]},)" << extra << R"("minecraft:particle_appearance_tinting":{"color":)"
            << color << "}}}}";
    }
    // As servers send them: r and g of variable.color are 1.
    static constexpr const char* kServerColor =
        R"([{"name":"variable.color","value":{"type":"member_array","value":[
        {"name":".r","value":{"type":"float","value":1.0}},{"name":".g","value":{"type":"float","value":1.0}}]}}])";
    const perlin::test::TempDirectory directory;
    const fs::path root = directory.Path();
};

TEST_F(ParticleTest, EmittersStartAndStop) {
    perlin::particle::DataParticles system;
    system.Configure({root.string()});
    system.ConfigureNow({});
    EXPECT_FALSE(system.Has("test:burst")) << "switching profiles discards a pending pack scan";
    system.Configure({});
    system.ConfigureNow({root.string()});
    EXPECT_TRUE(system.Has("test:burst")) << "definition loaded";
    EXPECT_FALSE(system.Has("test:missing")) << "missing definition";
    EXPECT_FALSE(system.SpawnBedrockEvent(2001, {}, 0)) << "block breaks stay on the terrain path";
    EXPECT_FALSE(system.SpawnBedrockEvent(0x4005, {}, 0)) << "missing smoke definition falls back";
    EXPECT_TRUE(system.SpawnBedrockEvent(0x4000 + 101, {}, 0)) << "instant event selects its emitter";
    system.Update(0.05f, {});
    EXPECT_EQ(system.Count(), 2) << "zero-duration emitter fires its initial burst";
    system.Update(0.05f, {});
    EXPECT_EQ(system.Count(), 2) << "zero-duration emitter does not repeat";
    system.Clear();
    EXPECT_TRUE(system.SpawnBedrockEvent(0x4014, {10, 64, 10}, 0))
        << "numeric heart event selects its emitter";
    system.Update(0.05f, {});
    EXPECT_EQ(system.Count(), 1) << "manual event emits exactly once";
    system.Clear();
}

TEST_F(ParticleTest, ExplosionEventsSelectTheirEffects) {
    perlin::particle::DataParticles system;
    system.ConfigureNow({root.string()});
    EXPECT_TRUE(system.SpawnBedrockEvent(0x4010, {}, 0));
    system.Update(0.05f, {});
    EXPECT_EQ(system.Count(), 1u);
    system.Clear();
    EXPECT_TRUE(system.SpawnBedrockEvent(0x4011, {}, 0));
    for (int i = 0; i < 6; ++i)
        system.Update(0.05f, {});
    EXPECT_EQ(system.Count(), 2u) << "one explosion does not loop forever";
}

TEST_F(ParticleTest, ExpressionsTintAndSizeParticles) {
    perlin::particle::DataParticles system;
    system.ConfigureNow({root.string()});
    const auto only = [&](const char* effect) {
        system.Clear();
        EXPECT_TRUE(system.Spawn(effect, {}, kServerColor));
        system.Update(0.05f, {});
        std::vector<perlin::particle::CustomQuad> drawn;
        system.Collect({}, {}, drawn);
        EXPECT_EQ(drawn.size(), 1u) << effect;
        return drawn.empty() ? perlin::particle::CustomQuad{} : drawn[0];
    };
    EXPECT_EQ(only("test:ash").abgr, 0xFF0080FFu)
        << "a tint reads the colours of the server and stays opaque";
    EXPECT_EQ(only("test:fade").abgr, 0xFF800080u) << "stops with expressions blend";
    EXPECT_EQ(only("test:grow").right.x, 0.25f) << "an expression sets the size for each frame";
}

TEST_F(ParticleTest, BlockExplosionsPushTheirPuffsAway) {
    perlin::particle::DataParticles system;
    system.ConfigureNow({root.string()});
    perlin::particle::BlockExplosion explosion;
    explosion.origin = {0.5, 64.5, 0.5};
    explosion.radius = 4;
    explosion.blocks = {{4, 64, 0}, {-4, 64, 0}};
    EXPECT_TRUE(system.SpawnBlockExplosion(explosion));
    system.Update(0.05f, {});
    std::vector<perlin::particle::CustomQuad> before, after;
    system.Collect({}, {}, before);
    system.Update(0.05f, {});
    system.Collect({}, {}, after);
    ASSERT_EQ(before.size(), 2u) << "one puff for each block";
    ASSERT_EQ(after.size(), 2u);
    for (size_t i = 0; i < before.size(); ++i) {
        const double side = before[i].centre.x < 0.5 ? -1 : 1;
        EXPECT_GT((after[i].centre.x - before[i].centre.x) * side, 0) << "puffs move away from the centre";
        EXPECT_LT(std::abs(before[i].centre.x - 0.5), 3) << "puffs start halfway to the block";
    }
}

TEST_F(ParticleTest, CrowdedScenesDropOnlyTheirOldestEmitters) {
    perlin::particle::DataParticles system;
    system.ConfigureNow({root.string()});
    for (int i = 0; i < 3000; ++i)
        system.Spawn("test:ash", {static_cast<double>(i), 0, 0}, kServerColor);
    system.Update(0.05f, {});
    std::vector<perlin::particle::CustomQuad> crowd;
    system.Collect({}, {}, crowd);
    EXPECT_GE(crowd.size(), 512u);
    EXPECT_LE(crowd.size(), 1024u);
    EXPECT_TRUE(std::ranges::any_of(crowd, [](const auto& quad) {
        return quad.centre.x == 2999;
    })) << "the newest effect stays";
    const size_t alive = system.Count();
    for (int i = 0; i < 300; ++i)
        system.Spawn("test:ash", {static_cast<double>(i), 5, 0}, kServerColor);
    system.Update(0.05f, {});
    EXPECT_GE(system.Count(), std::min<size_t>(alive, 700)) << "the particles of the others stay";
}

TEST_F(ParticleTest, BurstMovesAndExpires) {
    perlin::particle::DataParticles system;
    system.ConfigureNow({root.string()});
    EXPECT_TRUE(system.Spawn("test:burst", {10, 64, 10}));
    perlin::particle::DataWorld world;
    system.Update(0.05f, world);
    EXPECT_EQ(system.Count(), 12) << "instant emitter count";
    perlin::particle::CameraView view;
    std::vector<perlin::particle::CustomQuad> quads;
    system.Collect(view, world, quads);
    ASSERT_EQ(quads.size(), 12) << "quad per particle";
    using Output = perlin::particle::DataParticles::Output;
    auto reused = quads;
    reused.emplace_back();
    reused.front().texture = "old";
    reused.front().blockLight = 15;
    reused.front().skyLight = 15;
    system.Collect(view, world, reused, Output::Replace);
    ASSERT_EQ(reused.size(), quads.size()) << "replace stale frame data";
    EXPECT_EQ(reused.front().texture, quads.front().texture);
    EXPECT_EQ(reused.front().blockLight, -1);
    EXPECT_EQ(reused.front().skyLight, -1);
    system.Collect(view, world, reused);
    EXPECT_EQ(reused.size(), 2 * quads.size()) << "default collection appends";
    perlin::Frustum outside{};
    outside.planes[0][0] = 1;
    outside.planes[0][3] = -10000;
    view.frustum = &outside;
    std::vector<perlin::particle::CustomQuad> clipped;
    system.Collect(view, world, clipped);
    EXPECT_TRUE(clipped.empty()) << "offscreen particles keep simulating";
    EXPECT_EQ(system.Count(), 12);
    system.Collect(view, world, reused, Output::Replace);
    EXPECT_TRUE(reused.empty()) << "replace clears all culled quads";
    view.frustum = nullptr;
    ASSERT_FALSE(quads.empty()) << "texture path";
    EXPECT_EQ(quads[0].texture, "textures/particle/test");
    ASSERT_FALSE(quads.empty()) << "blend material";
    EXPECT_EQ(quads[0].blend, 2);
    double radius = 0;
    for (const auto& q : quads)
        radius = std::max(radius, std::abs(q.centre.x - 10.0) + std::abs(q.centre.z - 10.0));
    EXPECT_GT(radius, 0.1) << "particles move outward";
    for (int i = 0; i < 20; i++)
        system.Update(0.05f, world);
    EXPECT_EQ(system.Count(), 0) << "particles expire";
    quads.clear();
    system.Collect(view, world, quads);
    EXPECT_TRUE(quads.empty()) << "no quads after expiry";
}

TEST_F(ParticleTest, ConstantsMatchExpressions) {
    perlin::particle::DataWorld world;
    perlin::particle::CameraView view;
    perlin::Frustum outside{};
    outside.planes[0][0] = 1;
    // Identical effects, one using literals, one reading a zero-valued
    // expression. Exercise the constant fast paths and owner-index remapping.
    const std::string constant = R"({
      "particle_effect": {
        "description": {"identifier":"test:constant", "basic_render_parameters":{"material":"particles_blend", "texture":"textures/particle/test"}},
        "components": {
          "minecraft:emitter_rate_instant":{"num_particles":20},
          "minecraft:emitter_lifetime_once":{"active_time":0.05},
          "minecraft:particle_lifetime_expression":{"max_lifetime":0.35},
          "minecraft:particle_initial_speed":2,
          "minecraft:particle_motion_dynamic":{"linear_acceleration":[0,"-4",0]},
          "minecraft:particle_appearance_billboard":{"size":["0.125",0.125], "facing_camera_mode":"lookat_xyz"},
          "minecraft:particle_appearance_tinting":{"color":[1,0.5,0.25,1]}
        }
      }
    })";
    auto dynamic = constant;
    auto replace = [&](const std::string& from, const std::string& to) {
        dynamic.replace(dynamic.find(from), from.size(), to);
    };
    replace("test:constant", "test:dynamic");
    replace("\"-4\"", "\"-4+v.particle_age*0\"");
    replace("\"0.125\"", "\"0.125+v.particle_age*0\"");
    std::ofstream(root / "particles" / "constant.json") << constant;
    std::ofstream(root / "particles" / "dynamic.json") << dynamic;
    perlin::particle::DataParticles fast, reference;
    fast.ConfigureNow({root.string()});
    reference.ConfigureNow({root.string()});
    for (int frame = 0; frame < 120; ++frame) {
        if (frame % 3 == 0) {
            const glm::dvec3 at(frame, 64, 10);
            EXPECT_TRUE(fast.Spawn("test:constant", at));
            EXPECT_TRUE(reference.Spawn("test:dynamic", at));
        }
        fast.Update(0.025f, world);
        reference.Update(0.025f, world);
        EXPECT_EQ(fast.Count(), reference.Count()) << "constant particle count";
        std::vector<perlin::particle::CustomQuad> a, b;
        // Sweep the same clip plane across fixed and expression-sized particles.
        outside.planes[0][3] = 6.0f - static_cast<float>(frame);
        view.frustum = frame % 2 ? &outside : nullptr;
        fast.Collect(view, world, a);
        reference.Collect(view, world, b);
        ASSERT_EQ(a.size(), b.size()) << "constant quad count";
        for (size_t j = 0; j < std::min(a.size(), b.size()); ++j) {
            EXPECT_EQ(a[j].centre, b[j].centre) << "constant particle geometry and color equivalence";
            EXPECT_EQ(a[j].right, b[j].right);
            EXPECT_EQ(a[j].up, b[j].up);
            EXPECT_EQ(a[j].abgr, b[j].abgr);
            EXPECT_EQ(a[j].u0, b[j].u0);
            EXPECT_EQ(a[j].v0, b[j].v0);
            EXPECT_EQ(a[j].u1, b[j].u1);
            EXPECT_EQ(a[j].v1, b[j].v1);
            EXPECT_EQ(a[j].texture, b[j].texture);
            EXPECT_EQ(a[j].blend, b[j].blend);
            EXPECT_EQ(a[j].blockLight, b[j].blockLight);
            EXPECT_EQ(a[j].skyLight, b[j].skyLight);
        }
    }
}
