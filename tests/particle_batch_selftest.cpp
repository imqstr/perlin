// Batched particle expressions must match the per-particle scope path exactly.
// The reference definition is identical except for a random call that adds
// nothing to the result but disables batching for that definition.
#include "TempDirectory.hpp"
#include "client/systems/particle/DataParticles.hpp"

#include <algorithm>
#include <bit>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace {
    int failures = 0;
    void Check(bool ok, const std::string& what) {
        if (!ok) {
            std::printf("FAIL %s\n", what.c_str());
            failures++;
        }
    }

    std::string Effect(const std::string& id, const std::string& suffix) {
        // `suffix` multiplies selected expressions by exactly one.
        std::string text = R"json({
  "format_version": "1.10.0",
  "particle_effect": {
    "description": {"identifier": "@ID@",
      "basic_render_parameters": {"material": "particles_blend", "texture": "textures/particle/test"}},
    "curves": {
      "variable.fade": {"type": "catmull_rom", "input": "variable.particle_age", "horizontal_range": "variable.particle_lifetime", "nodes": [0, 1.0, 0.5, 0.0, 0]},
      "variable.pulse": {"type": "linear", "input": "variable.fade * 2", "nodes": [0.2, 1.0, 0.3]}
    },
    "components": {
      "minecraft:emitter_initialization": {"creation_expression": "variable.spread = 1.5 + variable.emitter_random_1;"},
      "minecraft:emitter_rate_instant": {"num_particles": 300},
      "minecraft:emitter_lifetime_once": {"active_time": 2},
      "minecraft:emitter_shape_sphere": {"radius": 0.5, "direction": "outwards"},
      "minecraft:particle_lifetime_expression": {"max_lifetime": "1 + variable.particle_random_1"},
      "minecraft:particle_initial_speed": 2,
      "minecraft:particle_motion_dynamic": {
        "linear_acceleration": ["math.sin(variable.particle_age * 360) * variable.spread", "-4 * variable.pulse@SUFFIX@", "variable.particle_random_2 - 0.5"],
        "linear_drag_coefficient": "0.5 + variable.fade * 0.25", "rotation_acceleration": "variable.particle_random_3 * 90"},
      "minecraft:particle_appearance_billboard": {
        "size": ["0.1 + variable.pulse * 0.2 * variable.spread", "math.clamp(variable.particle_age, 0, 0.3) + 0.05@SUFFIX@"],
        "facing_camera_mode": "rotate_xyz",
        "uv": {"texture_width": 128, "texture_height": 128, "uv": ["math.floor(variable.particle_random_4 * 8) * 8", 0], "uv_size": [8, 8]}},
      "minecraft:particle_appearance_tinting": {"color": ["variable.fade", "variable.pulse", "1 - variable.fade", "math.min(1, variable.particle_lifetime - variable.particle_age)"]}
    }
  }
})json";
        const auto replace = [&](const std::string& key, const std::string& value) {
            for (size_t at; (at = text.find(key)) != std::string::npos;)
                text.replace(at, key.size(), value);
        };
        replace("@ID@", id);
        replace("@SUFFIX@", suffix);
        return text;
    }

    bool SameQuad(const perlin::particle::CustomQuad& a, const perlin::particle::CustomQuad& b) {
        const auto f = [](float x) {
            return std::bit_cast<uint32_t>(x);
        };
        return a.texture == b.texture && a.blend == b.blend && a.blockLight == b.blockLight &&
               a.skyLight == b.skyLight && a.centre == b.centre && a.abgr == b.abgr && f(a.u0) == f(b.u0) &&
               f(a.v0) == f(b.v0) && f(a.u1) == f(b.u1) && f(a.v1) == f(b.v1) &&
               f(a.right.x) == f(b.right.x) && f(a.right.y) == f(b.right.y) && f(a.right.z) == f(b.right.z) &&
               f(a.up.x) == f(b.up.x) && f(a.up.y) == f(b.up.y) && f(a.up.z) == f(b.up.z);
    }
}

int main() {
    const perlin::test::TempDirectory temporary;
    const auto& root = temporary.Path();
    fs::create_directories(root / "particles");
    std::ofstream(root / "particles" / "batched.json") << Effect("test:batched", "");
    std::ofstream(root / "particles" / "reference.json")
        << Effect("test:reference", " * (1 + math.random(0, 0))");
    perlin::particle::DataParticles batched, reference;
    batched.ConfigureNow({root.string()});
    reference.ConfigureNow({root.string()});
    Check(batched.Has("test:batched") && reference.Has("test:reference"), "definitions load");
    perlin::particle::DataWorld world;
    perlin::particle::CameraView view;
    double batchedMs = 0, referenceMs = 0;
    for (int emitter = 0; emitter < 4; ++emitter) {
        const glm::dvec3 at(emitter * 3.0, 70, 0);
        Check(batched.Spawn("test:batched", at, R"({"variable.extra": 2})"), "spawn batched");
        Check(reference.Spawn("test:reference", at, R"({"variable.extra": 2})"), "spawn reference");
    }
    std::vector<perlin::particle::CustomQuad> a;
    for (int frame = 0; frame < 90; ++frame) {
        auto t0 = std::chrono::steady_clock::now();
        batched.Update(1.0f / 60, world);
        std::vector<perlin::particle::CustomQuad> b;
        batched.Collect(view, world, a, perlin::particle::DataParticles::Output::Replace);
        auto t1 = std::chrono::steady_clock::now();
        reference.Update(1.0f / 60, world);
        reference.Collect(view, world, b);
        auto t2 = std::chrono::steady_clock::now();
        batchedMs += std::chrono::duration<double, std::milli>(t1 - t0).count();
        referenceMs += std::chrono::duration<double, std::milli>(t2 - t1).count();
        Check(batched.Count() == reference.Count(), "same particle count at frame " + std::to_string(frame));
        Check(a.size() == b.size(), "same quad count at frame " + std::to_string(frame));
        for (size_t i = 0; i < std::min(a.size(), b.size()); ++i)
            if (!SameQuad(a[i], b[i])) {
                Check(false, "quad " + std::to_string(i) + " differs at frame " + std::to_string(frame));
                break;
            }
        if (failures > 5)
            break;
    }
    Check(batched.Count() > 500, "particles alive during the comparison");
    std::printf("particle frames: batched %.2f ms, per-particle scopes %.2f ms\n", batchedMs, referenceMs);
    if (failures)
        return 1;
    std::printf("particle_batch_selftest passed\n");
    return 0;
}
