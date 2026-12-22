#include "client/systems/particle/BlockHitEvent.hpp"
#include "client/systems/particle/DataParticles.hpp"
#include "client/systems/gfx/Frustum.hpp"
#include "client/systems/particle/TerrainTile.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;

namespace {
    int failures = 0;

    void Check(bool ok, const char* what) {
        if (!ok) {
            std::printf("FAIL %s\n", what);
            failures++;
        }
    }

    void CheckTerrainTiles() {
        using perlin::particle::TerrainTileFor;
        using perlin::particle::DecodeBlockHit;
        for (int face = 0; face < 6; ++face) {
            const auto packed = DecodeBlockHit(2014, (face << 24) | 0xabcdef);
            const auto direct = DecodeBlockHit(3603 + face, -1456724);
            Check(packed && packed->face == face && packed->runtimeId == 0xcdef, "packed hit face and ID");
            Check(direct && direct->face == face && direct->runtimeId == -1456724, "full hit runtime ID");
        }
        Check(!DecodeBlockHit(2014, 6 << 24) && !DecodeBlockHit(2001, 0), "reject invalid hit events");
        perlin::BlockAppearance grass;
        grass.top = 10;
        grass.side = 11;
        grass.bottom = 12;
        grass.overlayTile = 13;
        grass.overlayFrac = 1.0f;
        Check(TerrainTileFor(grass, 1, true).tile == 10, "grass top face uses the top texture");
        Check(TerrainTileFor(grass, 1, true).tintable, "grass top face takes the biome tint");
        for (int face : {2, 3, 4, 5}) {
            Check(TerrainTileFor(grass, face, true).tile == 12, "grass side face uses dirt");
            Check(!TerrainTileFor(grass, face, true).tintable, "grass side face is not tinted");
        }
        Check(TerrainTileFor(grass, 0, true).tile == 12, "grass bottom face uses dirt");
        Check(!TerrainTileFor(grass, 0, true).tintable, "grass bottom face is not tinted");
        Check(TerrainTileFor(grass, -1, true).tile == 10, "grass general texture stays the top");

        const auto debris = perlin::particle::BedrockTerrainTile(grass, true);
        Check(debris.tile == 12 && !debris.tintable, "Bedrock grass uses the uncoloured dirt texture");

        perlin::BlockAppearance log;
        log.top = 20;
        log.side = 21;
        log.bottom = 22;
        Check(TerrainTileFor(log, 1, false).tile == 20, "log top face");
        Check(TerrainTileFor(log, 0, false).tile == 22, "log bottom face");
        Check(TerrainTileFor(log, 2, false).tile == 21, "log side face");
        Check(TerrainTileFor(log, -1, false).tile == 21, "log general texture is the side");

        perlin::BlockAppearance furnace;
        furnace.top = 30;
        furnace.side = 31;
        furnace.bottom = 30;
        furnace.sideTile[0] = 32;
        furnace.sideTile[3] = 33;
        Check(TerrainTileFor(furnace, 5, false).tile == 32, "east face uses its own texture");
        Check(TerrainTileFor(furnace, 2, false).tile == 33, "north face uses its own texture");
        Check(TerrainTileFor(furnace, 3, false).tile == 31, "south face falls back to the side");
        Check(TerrainTileFor(furnace, 4, false).tile == 31, "west face falls back to the side");

        perlin::BlockAppearance topOnly;
        topOnly.top = 40;
        Check(TerrainTileFor(topOnly, 3, false).tile == 40, "missing face texture falls back");
    }
}

int main() {
    CheckTerrainTiles();
    const fs::path root = fs::temp_directory_path() / "perlin_particle_selftest";
    fs::remove_all(root);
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
    const auto writeTinted = [&](const std::string& name, const std::string& color,
                                 const std::string& extra = "", const std::string& size = "0.5") {
        std::ofstream(root / "particles" / (name + ".json"))
            << R"({"particle_effect":{"description":{"identifier":"test:)" << name
            << R"(","basic_render_parameters":{"material":"particles_alpha","texture":"t"}},"components":{
                "minecraft:emitter_rate_instant":{"num_particles":1},
                "minecraft:emitter_lifetime_once":{},
                "minecraft:particle_lifetime_expression":{"max_lifetime":1},
                "minecraft:particle_appearance_billboard":{"size":[")"
            << size << R"(",0.5]},)" << extra << R"("minecraft:particle_appearance_tinting":{"color":)"
            << color << "}}}}";
    };
    writeTinted("ash",
                R"({"gradient":{"0.0":["variable.color.r","variable.color.g * 0.5",0,0]},"interpolant":0})");
    writeTinted("fade", R"({"gradient":{"0.0":["variable.color.r",0,0,1],"1.0":[0,0,"variable.color.r",1]},
        "interpolant":"0.5"})");
    writeTinted("grow", "[1,1,1,1]",
                R"("minecraft:particle_initialization":{"per_render_expression":"variable.size = 0.25;"},)",
                "variable.size");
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
    perlin::particle::DataParticles system;
    system.Configure({root.string()});
    system.ConfigureNow({});
    Check(!system.Has("test:burst"), "switching profiles discards a pending pack scan");
    system.Configure({});
    system.ConfigureNow({root.string()});
    Check(system.Has("test:burst"), "definition loaded");
    Check(!system.Has("test:missing"), "missing definition");
    Check(!system.SpawnBedrockEvent(2001, {}, 0), "block breaks stay on the terrain path");
    Check(!system.SpawnBedrockEvent(0x4005, {}, 0), "missing smoke definition falls back");
    Check(system.SpawnBedrockEvent(0x4000 + 101, {}, 0), "instant event selects its emitter");
    system.Update(0.05f, {});
    Check(system.Count() == 2, "zero-duration emitter fires its initial burst");
    system.Update(0.05f, {});
    Check(system.Count() == 2, "zero-duration emitter does not repeat");
    system.Clear();
    Check(system.SpawnBedrockEvent(0x4010, {}, 0), "large explosion event selects a burst");
    system.Update(0.05f, {});
    Check(system.Count() == 1, "large explosion emits one sprite");
    system.Clear();
    Check(system.SpawnBedrockEvent(0x4011, {}, 0), "explosion seed selects the huge emitter");
    for (int i = 0; i < 6; ++i)
        system.Update(0.05f, {});
    Check(system.Count() == 2, "one explosion seed does not loop forever");
    system.Clear();
    {
        using perlin::particle::CustomQuad;
        const std::string color = R"([{"name":"variable.color","value":{"type":"member_array","value":[
            {"name":".r","value":{"type":"float","value":1.0}},{"name":".g","value":{"type":"float","value":1.0}}]}}])";
        const auto only = [&](const char* effect) {
            system.Clear();
            Check(system.Spawn(effect, {}, color), "tinted effect spawns");
            system.Update(0.05f, {});
            std::vector<CustomQuad> drawn;
            system.Collect({}, {}, drawn);
            Check(drawn.size() == 1, "tinted effect draws one quad");
            return drawn.empty() ? CustomQuad{} : drawn[0];
        };
        Check(only("test:ash").abgr == 0xFF0080FFu, "expression tint reads server colours and stays opaque");
        Check(only("test:fade").abgr == 0xFF800080u, "expression gradient stops interpolate");
        Check(only("test:grow").right.x == 0.25f, "per-render expressions set the size");

        system.Clear();
        perlin::particle::BlockExplosion explosion;
        explosion.origin = {0.5, 64.5, 0.5};
        explosion.radius = 4;
        explosion.blocks = {{4, 64, 0}, {-4, 64, 0}};
        Check(system.SpawnBlockExplosion(explosion), "block explosion finds its effect");
        system.Update(0.05f, {});
        std::vector<CustomQuad> before, after;
        system.Collect({}, {}, before);
        system.Update(0.05f, {});
        system.Collect({}, {}, after);
        Check(before.size() == 2 && after.size() == 2, "each block adds one puff");
        for (size_t i = 0; i < std::min(before.size(), after.size()); ++i) {
            const double side = before[i].centre.x < 0.5 ? -1 : 1;
            Check((after[i].centre.x - before[i].centre.x) * side > 0, "puffs move away from the centre");
            Check(std::abs(before[i].centre.x - 0.5) < 3, "puffs start halfway to the block");
        }

        // A busy scene evicts old emitters without touching the particles of the others.
        system.Clear();
        for (int i = 0; i < 3000; ++i)
            system.Spawn("test:ash", {double(i), 0, 0}, color);
        system.Update(0.05f, {});
        std::vector<CustomQuad> crowd;
        system.Collect({}, {}, crowd);
        Check(crowd.size() >= 512 && crowd.size() <= 1024, "a crowded scene keeps its recent emitters");
        Check(std::ranges::any_of(crowd,
                                  [](const CustomQuad& q) {
                                      return q.centre.x == 2999;
                                  }),
              "the newest effect survives eviction");
        const size_t alive = system.Count();
        for (int i = 0; i < 300; ++i)
            system.Spawn("test:ash", {double(i), 5, 0}, color);
        system.Update(0.05f, {});
        Check(system.Count() >= std::min<size_t>(alive, 700), "eviction keeps the surviving particles");
        system.Clear();
    }
    Check(system.SpawnBedrockEvent(0x4014, {10, 64, 10}, 0), "numeric heart event selects its emitter");
    system.Update(0.05f, {});
    Check(system.Count() == 1, "manual event emits exactly once");
    system.Clear();
    Check(system.Spawn("test:burst", {10, 64, 10}), "spawn");
    perlin::particle::DataWorld world;
    system.Update(0.05f, world);
    Check(system.Count() == 12, "instant emitter count");
    perlin::particle::CameraView view;
    std::vector<perlin::particle::CustomQuad> quads;
    system.Collect(view, world, quads);
    Check(quads.size() == 12, "quad per particle");
    using Output = perlin::particle::DataParticles::Output;
    auto reused = quads;
    reused.emplace_back();
    reused.front().texture = "old";
    reused.front().blockLight = 15;
    reused.front().skyLight = 15;
    system.Collect(view, world, reused, Output::Replace);
    Check(reused.size() == quads.size() && reused.front().texture == quads.front().texture &&
              reused.front().blockLight == -1 && reused.front().skyLight == -1,
          "replace stale frame data");
    system.Collect(view, world, reused);
    Check(reused.size() == 2 * quads.size(), "default collection appends");
    perlin::Frustum outside{};
    outside.planes[0][0] = 1;
    outside.planes[0][3] = -10000;
    view.frustum = &outside;
    std::vector<perlin::particle::CustomQuad> clipped;
    system.Collect(view, world, clipped);
    Check(clipped.empty() && system.Count() == 12, "offscreen particles keep simulating");
    system.Collect(view, world, reused, Output::Replace);
    Check(reused.empty(), "replace clears all culled quads");
    view.frustum = nullptr;
    Check(!quads.empty() && quads[0].texture == "textures/particle/test", "texture path");
    Check(!quads.empty() && quads[0].blend == 2, "blend material");
    double radius = 0;
    for (const auto& q : quads)
        radius = std::max(radius, std::abs(q.centre.x - 10.0) + std::abs(q.centre.z - 10.0));
    Check(radius > 0.1, "particles move outward");
    for (int i = 0; i < 20; i++)
        system.Update(0.05f, world);
    Check(system.Count() == 0, "particles expire");
    quads.clear();
    system.Collect(view, world, quads);
    Check(quads.empty(), "no quads after expiry");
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
            Check(fast.Spawn("test:constant", at), "constant spawn");
            Check(reference.Spawn("test:dynamic", at), "dynamic spawn");
        }
        fast.Update(0.025f, world);
        reference.Update(0.025f, world);
        Check(fast.Count() == reference.Count(), "constant particle count");
        std::vector<perlin::particle::CustomQuad> a, b;
        // Sweep the same clip plane across fixed and expression-sized particles.
        outside.planes[0][3] = 6.0f - static_cast<float>(frame);
        view.frustum = frame % 2 ? &outside : nullptr;
        fast.Collect(view, world, a);
        reference.Collect(view, world, b);
        Check(a.size() == b.size(), "constant quad count");
        for (size_t j = 0; j < std::min(a.size(), b.size()); ++j) {
            Check(a[j].centre == b[j].centre && a[j].right == b[j].right && a[j].up == b[j].up &&
                      a[j].abgr == b[j].abgr && a[j].u0 == b[j].u0 && a[j].v0 == b[j].v0 &&
                      a[j].u1 == b[j].u1 && a[j].v1 == b[j].v1 && a[j].texture == b[j].texture &&
                      a[j].blend == b[j].blend && a[j].blockLight == b[j].blockLight &&
                      a[j].skyLight == b[j].skyLight,
                  "constant particle geometry and color equivalence");
        }
    }
    fs::remove_all(root);
    std::printf(failures ? "particle_selftest FAILED\n" : "particle_selftest ok\n");
    return failures ? 1 : 0;
}
