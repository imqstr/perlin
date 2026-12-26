#include <functional>
#include "util/Env.hpp"
#include "client/systems/entity/EntityAssets.hpp"

#include "util/JsonValue.hpp"
#include "client/systems/resources/ServerPacks.hpp"
#include "client/systems/resources/OverlayStack.hpp"
#include "util/Paths.hpp"
#include "util/ThreadPool.hpp"
#include "util/FileIo.hpp"

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include "util/Log.hpp"
#include "util/Strings.hpp"

namespace perlin::entity {
    namespace fs = std::filesystem;
    using Json = json::Value;
    using molang::Expr;

    namespace {

        std::vector<fs::path> JsonFiles(const fs::path& dir) {
            std::vector<fs::path> files;
            std::error_code ec;
            for (const auto& e :
                 fs::recursive_directory_iterator(dir, fs::directory_options::skip_permission_denied, ec))
                if (e.is_regular_file() && e.path().extension() == ".json")
                    files.push_back(e.path());
            const auto legacy = [](const fs::path& p) {
                return p.filename().string().contains(".v1.");
            };
            std::ranges::sort(files, [&](const fs::path& a, const fs::path& b) {
                if (legacy(a) != legacy(b))
                    return legacy(a);
                return a < b;
            });
            return files;
        }

        void ParseEntity(const Json& doc, std::unordered_map<std::string, ClientEntityDef>& out) {
            const Json* client = doc.Find("minecraft:client_entity");
            const Json* desc = client ? client->Find("description") : nullptr;
            if (!desc || !desc->Find("identifier"))
                return;
            ClientEntityDef d;
            d.identifier = str::Lower(desc->Find("identifier")->StringOr(""));
            const auto readMap = [&](const char* key, auto& dest) {
                if (const Json* m = desc->Find(key); m && m->IsObject())
                    for (const auto& [k, v] : m->ObjectOrEmpty())
                        if (v.IsString())
                            dest[str::Lower(k)] = v.StringOrEmpty();
            };
            readMap("textures", d.textures);
            readMap("geometry", d.geometries);
            readMap("animations", d.animations);
            d.billboard = std::ranges::any_of(d.animations, [](const auto& entry) {
                return entry.second == "animation.actor.billboard";
            });
            readMap("materials", d.materials);
            readMap("particle_effects", d.particleEffects);
            if (const Json* scripts = desc->Find("scripts")) {
                d.initialize = ParseScript(scripts->Find("initialize"), d.identifier);
                d.preAnimation = ParseScript(scripts->Find("pre_animation"), d.identifier);
                if (const Json* l = scripts->Find("animate"); l && l->IsArray())
                    for (const Json& a : l->ArrayOrEmpty()) {
                        if (a.IsString())
                            d.animate.push_back({str::Lower(a.StringOrEmpty()), nullptr});
                        else if (a.IsObject())
                            for (const auto& [target, cond] : a.ObjectOrEmpty())
                                d.animate.push_back({str::Lower(target), ParseExpression(cond)});
                    }
                if (const Json* s = scripts->Find("scale"))
                    d.scale = ParseExpression(*s);
                static constexpr std::string_view kAxes[3] = {"scalex", "scaley", "scalez"};
                for (const auto& [key, value] : scripts->ObjectOrEmpty())
                    for (int axis = 0; axis < 3; axis++)
                        if (str::Lower(key) == kAxes[axis])
                            d.scaleAxis[axis] = ParseExpression(value);
            }
            if (d.animate.empty())
                if (const Json* acs = desc->Find("animation_controllers"); acs && acs->IsArray())
                    for (const Json& a : acs->ArrayOrEmpty())
                        if (a.IsObject())
                            for (const auto& [shortName, id] : a.ObjectOrEmpty())
                                if (id.IsString()) {
                                    const std::string key = str::Lower(shortName);
                                    d.controllers[key] = id.StringOrEmpty();
                                    d.animate.push_back({key, nullptr, true});
                                }
            if (const Json* rcs = desc->Find("render_controllers"); rcs && rcs->IsArray())
                for (const Json& r : rcs->ArrayOrEmpty()) {
                    if (r.IsString())
                        d.renderControllers.push_back({r.StringOrEmpty(), nullptr});
                    else if (r.IsObject())
                        for (const auto& [id, cond] : r.ObjectOrEmpty())
                            d.renderControllers.push_back({id, ParseExpression(cond)});
                }
            d.ok = !d.geometries.empty() || !d.renderControllers.empty();
            if (d.ok)
                out[d.identifier] = std::move(d);
        }

    }

    void EntityAssets::Configure(const std::string& newRoot) {
        if (loaded && root == newRoot) {
            SyncOverlays();
            return;
        }
        root = newRoot;
        loaded = false;
        overlayDirs.clear();
        overlayGeneration = 0;
        entities.clear();
        controllers.clear();
        nativePlayerRig.reset();
        playerExtras.reset();
        ownPlayerMotion.reset();
        packMovesPlayer = false;
        collisionBoxes.clear();
        seats.clear();
        animations = attachable::AnimationLibrary();
        javaAnimationOverrides = attachable::AnimationLibrary();
        geometries = attachable::GeometryLibrary();
        if (root.empty())
            return;
        materialLibrary.Load(root, materials);
        loadedMode = materials.ModeValue();
        LoadAll();
        loaded = true;
        ++revision;
        SyncOverlays();
    }

    bool EntityAssets::Current() const {
        return loaded && !packs.Mounting() && overlayGeneration == packs.OverlayGeneration();
    }

    bool EntityAssets::ConfigureAsync(const std::string& newRoot) {
        if (newRoot.empty())
            return false;
        const uint32_t generation = packs.OverlayGeneration();
        const auto mode = materials.ModeValue();
        if (loaded && root == newRoot && overlayGeneration == generation && loadedMode == mode) {
            if (stagedJob.valid() &&
                stagedJob.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
                try {
                    stagedJob.get();
                } catch (const std::exception& e) {
                    Log("entity", "discarded asset job: {}", e.what());
                }
            }
            // Drop the retired snapshot after publication, outside asset consumers.
            // Keep at most one retired snapshot, and reuse the worker for cleanup.
            if (staged && !stagedJob.valid() &&
                (!retiredJob.valid() ||
                 retiredJob.wait_for(std::chrono::seconds(0)) == std::future_status::ready)) {
                auto retired = std::move(staged);
                retiredJob = std::async(std::launch::async, [retired = std::move(retired)]() mutable {
                    retired.reset();
                });
            }
            return true;
        }
        // Publish only a complete, current stack. Keep the previously published
        // snapshot while mounting; never wait on a parse job on the frame thread.
        if (packs.Mounting())
            return loaded && root == newRoot;
        if (loaded && root == newRoot && loadedMode == mode && !stagedJob.valid() &&
            overlayGeneration != generation && packs.Overlays() == overlayDirs &&
            packs.OverlayGeneration() == generation) {
            overlayGeneration = generation;
            return true;
        }
        if (stagedJob.valid()) {
            if (stagedJob.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
                return loaded && root == newRoot;
            try {
                stagedJob.get();
            } catch (const std::exception& e) {
                Log("entity", "background asset preparation failed: {}", e.what());
                staged.reset();
                return loaded && root == newRoot;
            }
            if (staged && stagedRoot == newRoot && stagedGeneration == generation && stagedMode == mode &&
                packs.OverlayGeneration() == generation && !packs.Mounting()) {
                root = newRoot;
                overlayDirs = std::move(staged->overlayDirs);
                overlayGeneration = generation;
                loadedMode = mode;
                entities.swap(staged->entities);
                controllers.swap(staged->controllers);
                nativePlayerRig.swap(staged->nativePlayerRig);
                playerExtras.swap(staged->playerExtras);
                ownPlayerMotion.swap(staged->ownPlayerMotion);
                std::swap(packMovesPlayer, staged->packMovesPlayer);
                collisionBoxes.swap(staged->collisionBoxes);
                seats.swap(staged->seats);
                std::swap(animations, staged->animations);
                std::swap(javaAnimationOverrides, staged->javaAnimationOverrides);
                std::swap(geometries, staged->geometries);
                std::swap(materialLibrary, staged->materialLibrary);
                materials.SetRoot(root);
                loaded = true;
                ++revision;
                // The old snapshot now lives in staged. Its CPU-only storage
                // can be reclaimed on the next worker instead of during a draw.
                return true;
            }
        }
        const auto dirs = packs.Overlays();
        const auto fromServer = packs.Directories();
        if (packs.OverlayGeneration() != generation || packs.Mounting())
            return loaded && root == newRoot;
        auto retired = std::move(staged);
        staged = std::make_shared<EntityAssets>(packs, materials);
        stagedRoot = newRoot;
        stagedGeneration = generation;
        stagedMode = mode;
        auto job = staged;
        stagedJob = std::async(std::launch::async, [job, retired = std::move(retired), newRoot, dirs,
                                                    fromServer, mode]() mutable {
            retired.reset();
            job->root = newRoot;
            job->materialLibrary.LoadDetached(newRoot, mode);
            job->LoadAll();
            for (const auto& dir : dirs) {
                job->materialLibrary.AddDirectory(dir);
                job->LoadDirectory(dir, true, std::ranges::contains(fromServer, dir));
            }
            job->overlayDirs = dirs;
        });
        return loaded && root == newRoot;
    }

    void EntityAssets::SyncOverlays() {
        const uint32_t gen = packs.OverlayGeneration();
        if (gen == overlayGeneration || packs.Mounting())
            return;
        const std::vector<std::string> dirs = packs.Overlays();
        if (!CanAppendOverlayStack(overlayDirs, dirs)) {
            const std::string keep = root;
            loaded = false;
            root.clear();
            Configure(keep);
            return;
        }
        overlayGeneration = gen;
        const auto fromServer = packs.Directories();
        for (size_t i = overlayDirs.size(); i < dirs.size(); i++) {
            materialLibrary.AddDirectory(dirs[i]);
            LoadDirectory(dirs[i], true, std::ranges::contains(fromServer, dirs[i]));
        }
        overlayDirs = dirs;
        ++revision;
    }

    namespace {
        // The game builds its boats and rafts itself, so the pack has no model of them.
        const char* kBuiltinGeometry = R"GEO({
  "format_version": "1.8.0",
  "geometry.boat": {
    "texturewidth": 128, "textureheight": 64,
    "bones": [
      {"name": "root", "pivot": [0, 0, 0], "rotation": [0, -90, 0]},
      {"name": "bottom", "parent": "root", "pivot": [0, 3, 1], "rotation": [90, 0, 0], "cubes": [{"origin": [-14, -4, -2], "size": [28, 16, 3], "uv": [0, 0]}]},
      {"name": "back", "parent": "root", "pivot": [15, 2, 4], "rotation": [0, 90, 0], "cubes": [{"origin": [10, 3, 3], "size": [18, 6, 2], "uv": [0, 19]}]},
      {"name": "front", "parent": "root", "pivot": [-15, 2, 0], "rotation": [0, 270, 0], "cubes": [{"origin": [-23, 3, -1], "size": [16, 6, 2], "uv": [0, 27]}]},
      {"name": "right", "parent": "root", "pivot": [0, 2, -9], "rotation": [0, 180, 0], "cubes": [{"origin": [-14, 3, -10], "size": [28, 6, 2], "uv": [0, 35]}]},
      {"name": "left", "parent": "root", "pivot": [0, 2, 9], "cubes": [{"origin": [-14, 3, 8], "size": [28, 6, 2], "uv": [0, 43]}]},
      {"name": "paddle_left", "parent": "root", "pivot": [-3, 11, 9], "rotation": [-11.25, 0, -22.5], "cubes": [{"origin": [-4, 9, 4], "size": [2, 2, 18], "uv": [62, 0]}, {"origin": [-3.001, 8, 17], "size": [1, 6, 7], "uv": [62, 0]}]},
      {"name": "paddle_right", "parent": "root", "pivot": [-3, 11, -9], "rotation": [-11.25, 180, -22.5], "cubes": [{"origin": [-4, 9, -14], "size": [2, 2, 18], "uv": [62, 20]}, {"origin": [-4.001, 8, -1], "size": [1, 6, 7], "uv": [62, 20]}]}
    ]
  },
  "geometry.chest_boat": {
    "texturewidth": 128, "textureheight": 128,
    "bones": [
      {"name": "root", "pivot": [0, 0, 0], "rotation": [0, -90, 0]},
      {"name": "bottom", "parent": "root", "pivot": [0, 3, 1], "rotation": [90, 0, 0], "cubes": [{"origin": [-14, -4, -2], "size": [28, 16, 3], "uv": [0, 0]}]},
      {"name": "back", "parent": "root", "pivot": [15, 2, 4], "rotation": [0, 90, 0], "cubes": [{"origin": [10, 3, 3], "size": [18, 6, 2], "uv": [0, 19]}]},
      {"name": "front", "parent": "root", "pivot": [-15, 2, 0], "rotation": [0, 270, 0], "cubes": [{"origin": [-23, 3, -1], "size": [16, 6, 2], "uv": [0, 27]}]},
      {"name": "right", "parent": "root", "pivot": [0, 2, -9], "rotation": [0, 180, 0], "cubes": [{"origin": [-14, 3, -10], "size": [28, 6, 2], "uv": [0, 35]}]},
      {"name": "left", "parent": "root", "pivot": [0, 2, 9], "cubes": [{"origin": [-14, 3, 8], "size": [28, 6, 2], "uv": [0, 43]}]},
      {"name": "chest_bottom", "parent": "root", "pivot": [2, 11, -6], "rotation": [0, 90, 0], "cubes": [{"origin": [-10, 3, -6], "size": [12, 8, 12], "uv": [0, 76]}]},
      {"name": "chest_lid", "parent": "root", "pivot": [14, 10, -6], "rotation": [0, 90, 0], "cubes": [{"origin": [2, 10, -18], "size": [12, 5, 12], "uv": [0, 59], "inflate": 0.01}]},
      {"name": "chest_lock", "parent": "root", "pivot": [16, 10, 0], "rotation": [0, 90, 0], "cubes": [{"origin": [15, 8, -15], "size": [2, 4, 1], "uv": [0, 59]}]},
      {"name": "paddle_left", "parent": "root", "pivot": [-3, 11, 9], "rotation": [-11.25, 0, -22.5], "cubes": [{"origin": [-4, 9, 4], "size": [2, 2, 18], "uv": [62, 0]}, {"origin": [-3.001, 8, 17], "size": [1, 6, 7], "uv": [62, 0]}]},
      {"name": "paddle_right", "parent": "root", "pivot": [-3, 11, -9], "rotation": [-11.25, 180, -22.5], "cubes": [{"origin": [-4, 9, -14], "size": [2, 2, 18], "uv": [62, 20]}, {"origin": [-4.001, 8, -1], "size": [1, 6, 7], "uv": [62, 20]}]}
    ]
  },
  "geometry.raft": {
    "texturewidth": 128, "textureheight": 64,
    "bones": [
      {"name": "root", "pivot": [0, 0, 0], "rotation": [0, -90, 0]},
      {"name": "bottom_above", "parent": "root", "pivot": [0, 8, 1], "rotation": [90, 0, 0], "cubes": [{"origin": [-14, -1, -3], "size": [28, 20, 4], "uv": [0, 0]}]},
      {"name": "bottom_below", "parent": "root", "pivot": [0, 4, 3], "rotation": [90, 0, 0], "cubes": [{"origin": [-14, -1, -1], "size": [28, 16, 4], "uv": [0, 0]}]},
      {"name": "paddle_left", "parent": "root", "pivot": [-3, 11, 9], "rotation": [-11.25, 0, -22.5], "cubes": [{"origin": [-4, 9, 4], "size": [2, 2, 18], "uv": [0, 24]}, {"origin": [-3.001, 8, 17], "size": [1, 6, 7], "uv": [0, 24]}]},
      {"name": "paddle_right", "parent": "root", "pivot": [-3, 11, -9], "rotation": [-11.25, 180, -22.5], "cubes": [{"origin": [-4, 9, -14], "size": [2, 2, 18], "uv": [40, 24]}, {"origin": [-4.001, 8, -1], "size": [1, 6, 7], "uv": [40, 24]}]}
    ]
  },
  "geometry.chest_raft": {
    "texturewidth": 128, "textureheight": 128,
    "bones": [
      {"name": "root", "pivot": [0, 0, 0], "rotation": [0, -90, 0]},
      {"name": "bottom_above", "parent": "root", "pivot": [0, 8, 1], "rotation": [90, 0, 0], "cubes": [{"origin": [-14, -1, -3], "size": [28, 20, 4], "uv": [0, 0]}]},
      {"name": "bottom_below", "parent": "root", "pivot": [0, 4, 3], "rotation": [90, 0, 0], "cubes": [{"origin": [-14, -1, -1], "size": [28, 16, 4], "uv": [0, 0]}]},
      {"name": "chest_bottom", "parent": "root", "pivot": [2, 16, -6], "rotation": [0, 90, 0], "cubes": [{"origin": [-10, 8, -6], "size": [12, 8, 12], "uv": [0, 76]}]},
      {"name": "chest_lid", "parent": "root", "pivot": [14, 15, -6], "rotation": [0, 90, 0], "cubes": [{"origin": [2, 15, -18], "size": [12, 5, 12], "uv": [0, 59], "inflate": 0.01}]},
      {"name": "chest_lock", "parent": "root", "pivot": [16, 15, 0], "rotation": [0, 90, 0], "cubes": [{"origin": [15, 13, -15], "size": [2, 4, 1], "uv": [0, 59]}]},
      {"name": "paddle_left", "parent": "root", "pivot": [-3, 11, 9], "rotation": [-11.25, 0, -22.5], "cubes": [{"origin": [-4, 9, 4], "size": [2, 2, 18], "uv": [0, 24]}, {"origin": [-3.001, 8, 17], "size": [1, 6, 7], "uv": [0, 24]}]},
      {"name": "paddle_right", "parent": "root", "pivot": [-3, 11, -9], "rotation": [-11.25, 180, -22.5], "cubes": [{"origin": [-4, 9, -14], "size": [2, 2, 18], "uv": [40, 24]}, {"origin": [-4.001, 8, -1], "size": [1, 6, 7], "uv": [40, 24]}]}
    ]
  }
})GEO";
        const char* kBoatController = R"RC({
  "format_version": "1.8.0",
  "render_controllers": {
    "controller.render.perlin_boat": {
      "arrays": {"textures": {"Array.woods": ["Texture.oak", "Texture.spruce", "Texture.birch", "Texture.jungle",
        "Texture.acacia", "Texture.darkoak", "Texture.mangrove", "Texture.bamboo", "Texture.cherry",
        "Texture.paleoak", "Texture.poplar"]}},
      "geometry": "query.variant == 7 ? Geometry.raft : Geometry.default",
      "textures": ["Array.woods[query.variant]"]
    }
  }
})RC";
    }

    namespace {
        const char* kJavaAnimations = R"JAVA({
  "format_version": "1.8.0",
  "animations": {
    "animation.player.bob": {
      "loop": true,
      "bones": {
        "rightarm": {"rotation": ["math.sin(query.life_time * 76.8) * 2.865", 0.0, "(math.cos(query.life_time * 103.2) * 2.865) + 2.865"]},
        "leftarm": {"rotation": ["-math.sin(query.life_time * 76.8) * 2.865", 0.0, "-((math.cos(query.life_time * 103.2) * 2.865) + 2.865)"]}
      }
    },
    "animation.player.bob.stationary": {
      "loop": true,
      "bones": {
        "rightarm": {"rotation": ["math.sin(query.life_time * 76.8) * 2.865", 0.0, "(math.cos(query.life_time * 103.2) * 2.865) + 2.865"]},
        "leftarm": {"rotation": ["-math.sin(query.life_time * 76.8) * 2.865", 0.0, "-((math.cos(query.life_time * 103.2) * 2.865) + 2.865)"]}
      }
    },
    "animation.player.move.legs": {
      "loop": true,
      "bones": {
        "leftleg": {"rotation": ["variable.tcos0 * -1.4", -0.2865, -0.2865]},
        "rightleg": {"rotation": ["variable.tcos0 * 1.4", 0.2865, 0.2865]}
      }
    },
    "animation.player.sneaking": {
      "loop": true,
      "bones": {}
    },
    "animation.player.java_marker_v2": {"loop": true, "bones": {}},
    "animation.humanoid.bob": {
      "loop": true,
      "bones": {
        "rightarm": {"rotation": ["math.sin(query.life_time * 76.8) * 2.865", 0.0, "(math.cos(query.life_time * 103.2) * 2.865) + 2.865"]},
        "leftarm": {"rotation": ["-math.sin(query.life_time * 76.8) * 2.865", 0.0, "((math.cos(query.life_time * 103.2) * 2.865) + 2.865) * -1.0"]}
      }
    },
    "animation.humanoid.move": {
      "loop": true,
      "bones": {
        "leftarm": {"rotation": ["variable.tcos0", 0.0, 0.0]},
        "rightarm": {"rotation": ["-variable.tcos0", 0.0, 0.0]},
        "leftleg": {"rotation": ["variable.tcos0 * -1.4", -0.2865, -0.2865]},
        "rightleg": {"rotation": ["variable.tcos0 * 1.4", 0.2865, 0.2865]}
      }
    },
    "animation.polarbear.move": {
      "loop": true,
      "bones": {
        "body": {"rotation": ["(query.standing_scale * 63) - this", 0.0, 0.0]}
      }
    },
    "animation.humanoid.attack.rotations": {
      "loop": true,
      "bones": {
        "body": {"rotation": [0.0, "variable.attack_time > 0 ? math.sin(math.sqrt(variable.attack_time) * 360) * 11.46 - this : 0.0", 0.0]},
        "leftarm": {"rotation": ["variable.attack_time > 0 ? math.sin(math.sqrt(variable.attack_time) * 360) * 11.46 : 0.0", "variable.attack_time > 0 ? math.sin(math.sqrt(variable.attack_time) * 360) * 11.46 : 0.0", 0.0]},
        "rightarm": {"rotation": [
          "variable.attack_time > 0 ? -((math.sin((1.0 - math.pow(1.0 - variable.attack_time, 4.0)) * 180.0) * 1.2 + math.sin(variable.attack_time * 180.0) * -((query.target_x_rotation * 0.017453) - 0.7) * 0.75) * 57.2958) : 0.0",
          "variable.attack_time > 0 ? math.sin(math.sqrt(variable.attack_time) * 360) * 11.46 * 3.0 : 0.0",
          "variable.attack_time > 0 ? math.sin(variable.attack_time * 180.0) * -22.92 : 0.0"]}
      }
    }
  }
})JAVA";
        void LoadJavaOverrides(attachable::AnimationLibrary& animations) {
            if (PERLIN_ENV("PERLIN_NO_JAVA_ANIMATIONS"))
                return;
            const fs::path dir = fs::path(paths::DataDir()) / "animation_overrides";
            std::error_code ec;
            const fs::path file = dir / "java.animation.json";
            {
                const bool current = perlin::file::Read(file).contains("animation.player.java_marker_v2");
                if (!current) {
                    fs::create_directories(dir, ec);
                    std::ofstream out(file, std::ios::binary);
                    out << kJavaAnimations;
                }
            }
            std::string text;
            for (const fs::path& p : fs::directory_iterator(dir, ec))
                if (p.extension() == ".json") {
                    const std::string contents = file::Read(p);
                    animations.LoadAnimations(contents);
                    Log("entity", "animation override {}", p.filename().string());
                }
        }
    }

    namespace {
        // The public samples lost "bind_pose_rotation" when their models moved to format 1.21, so the body
        // of a llama stood upright. Older samples still have the turns and keep them.
        void RestoreBindPoses(attachable::GeometryLibrary& geometries) {
            struct Turn {
                const char *geometry, *bone;
                glm::vec3 degrees;
            };
            static const Turn kTurns[] = {
                {"geometry.cat", "body", {90, 0, 0}},
                {"geometry.cat", "tail1", {90, 0, 0}},
                {"geometry.cat", "tail2", {90, 0, 0}},
                {"geometry.ocelot.v1.8", "body", {90, 0, 0}},
                {"geometry.ocelot.v1.8", "tail1", {90, 0, 0}},
                {"geometry.ocelot.v1.8", "tail2", {90, 0, 0}},
                {"geometry.fox", "body", {90, 0, 0}},
                {"geometry.fox", "tail", {80, 0, 0}},
                {"geometry.llama.v1.8", "body", {90, 0, 0}},
                {"geometry.parrot", "body", {28.287f, 0, 0}},
                {"geometry.parrot", "feather", {-12.685f, 0, 0}},
                {"geometry.polarbear", "body", {90, 0, 0}},
                {"geometry.rabbit.v1.8", "body", {-20, 0, 0}},
                {"geometry.rabbit.v1.8", "tail", {-20, 0, 0}},
                {"geometry.rabbit.v1.8", "haunchleft", {-20, 0, 0}},
                {"geometry.rabbit.v1.8", "haunchright", {-20, 0, 0}},
                {"geometry.rabbit.v1.8", "frontlegleft", {-10, 0, 0}},
                {"geometry.rabbit.v1.8", "frontlegright", {-10, 0, 0}},
                {"geometry.rabbit.v1.8", "earleft", {0, 15, 0}},
                {"geometry.rabbit.v1.8", "earright", {0, -15, 0}},
                {"geometry.snowgolem.v1.8", "arm1", {0, 0, 57.3f}},
                {"geometry.snowgolem.v1.8", "arm2", {0, 180, -57.3f}},
                {"geometry.villager_v2", "brim", {-90, 0, 0}},
            };
            for (const Turn& turn : kTurns)
                geometries.TurnBoxes(turn.geometry, turn.bone, turn.degrees);
            geometries.Attach("geometry.zombie.villager.v1.8", "hat", "head");
        }

        void AddDefaultController(const std::string& id, ClientEntityDef& def) {
            if (!def.renderControllers.empty() || def.geometries.empty())
                return;
            static const std::unordered_map<std::string_view, const char*> rafts{
                {"minecraft:boat", "geometry.raft"}, {"minecraft:chest_boat", "geometry.chest_raft"}};
            const auto raft = rafts.find(id);
            const auto wood = def.textures.find("default");
            if (raft != rafts.end() && wood != def.textures.end()) {
                // Older packs do not have every wood.
                for (const char* name : {"oak", "spruce", "birch", "jungle", "acacia", "darkoak", "mangrove",
                                         "bamboo", "cherry", "paleoak", "poplar"})
                    def.textures.try_emplace(name, wood->second);
                def.geometries.emplace("raft", raft->second);
                def.renderControllers.push_back({"controller.render.perlin_boat", nullptr});
            } else {
                def.renderControllers.push_back({"controller.render.perlin_implicit_default", nullptr});
            }
        }
    }

    void EntityAssets::LoadAll() {
        const auto start = std::chrono::steady_clock::now();
        std::string text;
        geometries.Load(kBuiltinGeometry);
        {
            Json boats;
            std::string error;
            if (Json::Parse(kBoatController, boats, error))
                ParseRenderControllers(boats, controllers);
        }
        for (const fs::path& p : JsonFiles(fs::path(root) / "models" / "entity"))
            if (file::Read(p, text))
                geometries.Load(text);
        if (file::Read(fs::path(root) / "models" / "mobs.json", text))
            geometries.Load(text);
        for (const fs::path& p : JsonFiles(fs::path(root) / "animations"))
            if (file::Read(p, text))
                animations.LoadAnimations(text);
        geometries.Detach("geometry.polarbear", {"head", "leg0", "leg1", "leg2", "leg3"});
        RestoreBindPoses(geometries);
        LoadJavaOverrides(javaAnimationOverrides);
        for (const fs::path& p : JsonFiles(fs::path(root) / "animation_controllers"))
            if (file::Read(p, text))
                animations.LoadControllers(text);
        ThreadPool pool(BackgroundThreads(), true);
        const auto parseAll = [&pool](const std::vector<fs::path>& files, std::vector<Json>& docs,
                                      std::vector<char>& ok) {
            docs.assign(files.size(), Json());
            ok.assign(files.size(), 0);
            pool.ParallelFor(files.size(), [&](size_t i) {
                std::string body, error;
                ok[i] = file::Read(files[i], body) && Json::Parse(body, docs[i], error) ? 1 : 0;
            });
        };
        {
            const std::vector<fs::path> files = JsonFiles(fs::path(root) / "render_controllers");
            std::vector<Json> docs;
            std::vector<char> ok;
            parseAll(files, docs, ok);
            for (size_t i = 0; i < files.size(); i++)
                if (ok[i])
                    ParseRenderControllers(docs[i], controllers);
        }
        {
            const std::vector<fs::path> files = JsonFiles(fs::path(root) / "entity");
            std::vector<Json> docs;
            std::vector<char> ok;
            parseAll(files, docs, ok);
            for (size_t i = 0; i < files.size(); i++)
                if (ok[i])
                    ParseEntity(docs[i], entities);
        }
        {
            std::function<const Json*(const Json&)> findBox = [&](const Json& j) -> const Json* {
                if (j.IsObject()) {
                    if (const Json* box = j.Find("minecraft:collision_box"); box && box->IsObject())
                        return box;
                    for (const auto& [k, v] : j.ObjectOrEmpty())
                        if (const Json* r = findBox(v))
                            return r;
                }
                return nullptr;
            };
            const std::vector<fs::path> behaviorFiles =
                JsonFiles(fs::path(root).parent_path() / "behavior_pack" / "entities");
            std::vector<Json> behaviorDocs;
            std::vector<char> behaviorOk;
            parseAll(behaviorFiles, behaviorDocs, behaviorOk);
            for (size_t behaviorIndex = 0; behaviorIndex < behaviorFiles.size(); behaviorIndex++) {
                if (!behaviorOk[behaviorIndex])
                    continue;
                const Json& doc = behaviorDocs[behaviorIndex];
                const Json* entity = doc.Find("minecraft:entity");
                const Json* desc = entity ? entity->Find("description") : nullptr;
                const Json* id = desc ? desc->Find("identifier") : nullptr;
                if (!id || !id->IsString() || !entity)
                    continue;
                {
                    std::function<const Json*(const Json&)> findRide = [&](const Json& j) -> const Json* {
                        if (j.IsObject()) {
                            if (const Json* r = j.Find("minecraft:rideable"); r && r->IsObject())
                                return r;
                            for (const auto& [k, v] : j.ObjectOrEmpty())
                                if (const Json* r = findRide(v))
                                    return r;
                        }
                        return nullptr;
                    };
                    if (const Json* ride = findRide(*entity))
                        if (const Json* seat = ride->Find("seats")) {
                            const Json* first = seat->IsArray() && !seat->ArrayOrEmpty().empty()
                                                    ? &seat->ArrayOrEmpty()[0]
                                                    : seat;
                            if (const Json* pos = first->IsObject() ? first->Find("position") : nullptr)
                                if (pos->IsArray() && pos->ArrayOrEmpty().size() >= 3 &&
                                    pos->ArrayOrEmpty()[0].IsNumber())
                                    seats[id->StringOrEmpty()] = {
                                        static_cast<float>(pos->ArrayOrEmpty()[0].NumberOr()),
                                        static_cast<float>(pos->ArrayOrEmpty()[1].NumberOr()),
                                        static_cast<float>(pos->ArrayOrEmpty()[2].NumberOr())};
                        }
                }
                if (const Json* box = findBox(*entity)) {
                    const Json* w = box->Find("width");
                    const Json* hgt = box->Find("height");
                    if (w && hgt && w->IsNumber() && hgt->IsNumber())
                        collisionBoxes[id->StringOrEmpty()] = {static_cast<float>(w->NumberOr()),
                                                               static_cast<float>(hgt->NumberOr())};
                }
            }
        }
        for (auto& [id, def] : entities)
            AddDefaultController(id, def);
        for (const auto& [id, def] : entities)
            for (const auto& ref : def.renderControllers)
                if (!controllers.contains(ref.id)) {
                    RenderControllerDef rc;
                    rc.geometry = Expr::Parse("Geometry.default");
                    rc.textures.push_back(Expr::Parse("Texture.default"));
                    controllers[ref.id] = std::move(rc);
                }
        CaptureNativePlayerRig();
        const double ms =
            std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
        Log("entity", "loaded {} entity definitions, {} geometries, {} render controllers in {} ms",
            entities.size(), geometries.Size(), controllers.size(), static_cast<int>(ms));
    }

    void EntityAssets::CaptureNativePlayerRig() {
        const auto player = entities.find("minecraft:player");
        if (player == entities.end())
            return;
        auto& rig = nativePlayerRig.emplace();
        rig.definition = player->second;
        const auto captureController = [&](const std::string& id) {
            if (const auto controller = controllers.find(id); controller != controllers.end())
                rig.controllers.try_emplace(id, controller->second);
        };
        for (const auto& controller : rig.definition.renderControllers)
            captureController(controller.id);
        captureController("controller.render.player.cape");

        const auto captureGeometry = [&](const std::string& id) {
            if (const auto* geometry = geometries.Find(id))
                rig.geometries.try_emplace(id, *geometry);
        };
        for (const auto& [alias, id] : rig.definition.geometries)
            captureGeometry(id);
        captureGeometry("geometry.humanoid.customSlim");
        captureGeometry("geometry.elytra");
        geometries.ForEach([&](const attachable::Geometry& geometry) {
            if (geometry.linked && (geometry.id.starts_with("geometry.player.armor.") ||
                                    geometry.id.starts_with("geometry.humanoid.armor.")))
                rig.geometries.try_emplace(geometry.id, geometry);
        });
        for (const auto& [id, geometry] : rig.geometries)
            for (const auto& bone : geometry.bones)
                rig.bones.insert(bone.name);
        for (const auto& [alias, name] : rig.definition.materials)
            rig.materials.try_emplace(name, materialLibrary.Find(name));
        rig.materials.try_emplace("entity_alphatest", materialLibrary.Find("entity_alphatest"));
    }

    void EntityAssets::CapturePlayerExtras() {
        playerExtras.reset();
        const auto player = entities.find("minecraft:player");
        if (!nativePlayerRig || player == entities.end())
            return;
        const ClientEntityDef& own = nativePlayerRig->definition;
        ClientEntityDef extras = player->second;
        std::erase_if(extras.renderControllers, [&](const ClientEntityDef::Controller& entry) {
            return entry.id == "controller.render.perlin_implicit_default" ||
                   std::ranges::contains(own.renderControllers, entry.id, &ClientEntityDef::Controller::id);
        });
        if (!extras.renderControllers.empty())
            playerExtras = std::move(extras);
    }

    std::vector<uint64_t> EntityAssets::PlayerMotion() const {
        std::vector<uint64_t> out;
        const auto player = entities.find("minecraft:player");
        if (player == entities.end())
            return out;
        const ClientEntityDef& def = player->second;
        const auto add = [&](const ExprPtr& expression) {
            out.push_back(expression ? expression->Hash() : 0);
        };
        std::ranges::for_each(def.initialize, add);
        std::ranges::for_each(def.preAnimation, add);
        add(def.scale);
        const std::hash<std::string> hash;
        for (const auto& entry : def.animate) {
            out.push_back(hash(entry.name));
            add(entry.weight);
        }
        for (const auto& [name, id] : def.animations) {
            out.push_back(hash(name));
            out.push_back(animations.Source(id));
        }
        return out;
    }

    void EntityAssets::LoadDirectory(const std::string& dir, bool overlay, bool fromServer) {
        if (fromServer && !ownPlayerMotion)
            ownPlayerMotion = PlayerMotion();
        std::string text;
        size_t before = entities.size();
        for (const fs::path& p : JsonFiles(fs::path(dir) / "models" / "entity"))
            if (file::Read(p, text))
                geometries.Load(text);
        if (file::Read(fs::path(dir) / "models" / "mobs.json", text))
            geometries.Load(text);
        for (const fs::path& p : JsonFiles(fs::path(dir) / "models" / "blocks"))
            if (file::Read(p, text))
                geometries.Load(text);
        for (const fs::path& p : JsonFiles(fs::path(dir) / "animations"))
            if (file::Read(p, text))
                animations.LoadAnimations(text, overlay ? &javaAnimationOverrides : nullptr);
        for (const fs::path& p : JsonFiles(fs::path(dir) / "animation_controllers"))
            if (file::Read(p, text))
                animations.LoadControllers(text);
        for (const fs::path& p : JsonFiles(fs::path(dir) / "render_controllers")) {
            Json doc;
            std::string error;
            if (file::Read(p, text) && Json::Parse(text, doc, error))
                ParseRenderControllers(doc, controllers);
        }
        size_t failed = 0;
        for (const fs::path& p : JsonFiles(fs::path(dir) / "entity")) {
            Json doc;
            std::string error;
            if (!file::Read(p, text))
                continue;
            if (Json::Parse(text, doc, error))
                ParseEntity(doc, entities);
            else if (failed++ < 3)
                Log("entity", "cannot parse {}: {}", p.string(), error);
        }
        for (auto& [id, def] : entities)
            AddDefaultController(id, def);
        for (const auto& [id, def] : entities)
            for (const auto& ref : def.renderControllers)
                if (!controllers.contains(ref.id)) {
                    RenderControllerDef rc;
                    rc.geometry = Expr::Parse("Geometry.default");
                    rc.textures.push_back(Expr::Parse("Texture.default"));
                    controllers[ref.id] = std::move(rc);
                }
        CapturePlayerExtras();
        packMovesPlayer = ownPlayerMotion && *ownPlayerMotion != PlayerMotion();
        Log("entity", "pack {}: {} new entity definitions, {} geometries total", dir,
            (entities.size() - before), geometries.Size());
    }

    const ClientEntityDef* EntityAssets::Entity(const std::string& identifier, bool nativePlayer) const {
        if (nativePlayer)
            return nativePlayerRig && identifier == "minecraft:player" ? &nativePlayerRig->definition
                                                                       : nullptr;
        auto it = entities.find(identifier);
        if (it == entities.end())
            it = entities.find(str::Lower(identifier));
        if (it == entities.end() && identifier == "minecraft:spectral_arrow")
            it = entities.find("minecraft:arrow");
        return it == entities.end() ? nullptr : &it->second;
    }

    const attachable::Geometry* EntityAssets::Geometry(const std::string& id, bool nativePlayer) const {
        if (!nativePlayer)
            return geometries.Find(id);
        if (!nativePlayerRig)
            return nullptr;
        const auto it = nativePlayerRig->geometries.find(id);
        return it == nativePlayerRig->geometries.end() ? nullptr : &it->second;
    }

    MaterialInfo EntityAssets::Material(const std::string& name, bool nativePlayer) const {
        if (!nativePlayer)
            return materialLibrary.Find(name);
        if (nativePlayerRig)
            if (const auto it = nativePlayerRig->materials.find(name); it != nativePlayerRig->materials.end())
                return it->second;
        return MaterialLibrary::Builtin(name);
    }

    bool EntityAssets::Seat(const std::string& identifier, float& x, float& y, float& z) const {
        const auto it = seats.find(identifier);
        if (it == seats.end())
            return false;
        x = it->second[0];
        y = it->second[1];
        z = it->second[2];
        return true;
    }

    bool EntityAssets::CollisionBox(const std::string& identifier, float& width, float& height) const {
        const auto it = collisionBoxes.find(identifier);
        if (it == collisionBoxes.end())
            return false;
        width = it->second.first;
        height = it->second.second;
        return true;
    }

    const RenderControllerDef* EntityAssets::RenderController(const std::string& id,
                                                              bool nativePlayer) const {
        if (nativePlayer && !nativePlayerRig)
            return nullptr;
        const auto& controllers = nativePlayer ? nativePlayerRig->controllers : this->controllers;
        const auto it = controllers.find(id);
        return it == controllers.end() ? nullptr : &it->second;
    }
}
