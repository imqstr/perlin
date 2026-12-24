#include "client/features/packs/PackManager.hpp"
#include "client/selftest/Check.hpp"
#include "client/selftest/SelfTestGlobals.hpp"
#include "client/selftest/SelfTests.hpp"
#include "client/selftest/TestEnvironment.hpp"
#include "util/Paths.hpp"

#include <miniz.h>

#include <chrono>
#include <fstream>
#include <initializer_list>
#include <string_view>
#include <thread>

namespace {
    using namespace perlin;

    struct Rig {
        Options options;
        std::unique_ptr<RenderContext> renderer;
        std::unique_ptr<LevelRenderer> levelRenderer;
        std::unique_ptr<ThreadPool> worldWorkers;
        std::unique_ptr<ui::Hud> hud;
        ui::HudState hudState;
        HandRenderer handRenderer;
        entity::EntityRenderer entityRenderer{selftest::G().uiAssets, selftest::G().mcFont,
                                              selftest::G().blockRegistry, selftest::G().serverPacks,
                                              selftest::G().materials};
        audio::AudioEngine audioEngine;
        audio::SoundSystem sounds{audioEngine};
        ui::ChatLog chat;
        uint64_t ticks = 0;
        ShaderPackCache shaderPackCache;
        int stopHeld = 0, reloaded = 0, levelScreensReset = 0;
        std::vector<std::string> modPacks;
        packs::PackManager manager{packs::PackManager::Deps{options,
                                                            selftest::G().uiAssets,
                                                            selftest::G().texturePack,
                                                            selftest::G().serverPacks,
                                                            selftest::G().serverBlocks,
                                                            selftest::G().jsonScreens,
                                                            selftest::G().mcFont,
                                                            selftest::G().shaderPack,
                                                            selftest::G().blockRegistry,
                                                            selftest::G().lightRegistry,
                                                            renderer,
                                                            levelRenderer,
                                                            worldWorkers,
                                                            hud,
                                                            entityRenderer,
                                                            handRenderer,
                                                            hudState,
                                                            audioEngine,
                                                            sounds,
                                                            chat,
                                                            ticks,
                                                            shaderPackCache,
                                                            [this] {
                                                                stopHeld++;
                                                            },
                                                            [this] {
                                                                return modPacks;
                                                            },
                                                            [this] {
                                                                reloaded++;
                                                            },
                                                            [this] {
                                                                levelScreensReset++;
                                                            }}};
    };

    void Pause(int ms) {
        std::this_thread::sleep_for(std::chrono::milliseconds(ms));
    }

    std::string MakeZip(const std::string& path,
                        std::initializer_list<std::pair<const char*, std::string_view>> entries = {}) {
        std::filesystem::create_directories(std::filesystem::path(path).parent_path());
        mz_zip_archive zip{};
        mz_zip_writer_init_file(&zip, path.c_str(), 0);
        const std::string manifest = "{}";
        mz_zip_writer_add_mem(&zip, "manifest.json", manifest.data(), manifest.size(), MZ_DEFAULT_LEVEL);
        mz_zip_writer_add_mem(&zip, "textures/probe.txt", "x", 1, MZ_DEFAULT_LEVEL);
        for (const auto& [name, data] : entries)
            mz_zip_writer_add_mem(&zip, name, data.data(), data.size(), MZ_DEFAULT_LEVEL);
        mz_zip_writer_finalize_archive(&zip);
        mz_zip_writer_end(&zip);
        return path;
    }

    void Write(const std::string& path, const std::string& body) {
        std::filesystem::create_directories(std::filesystem::path(path).parent_path());
        std::ofstream(path, std::ios::binary) << body;
    }

    void PlayerRigAssets(selftest::Checker& t, const std::string& directory) {
        const auto base = directory + "/stock";
        const auto player = [](std::string_view texture) {
            return std::string(R"({"minecraft:client_entity":{"description":{"identifier":"minecraft:player",
                "geometry":{"default":"geometry.humanoid.custom"},"materials":{"default":"test_player"},
                "render_controllers":["controller.render.test_player"],"textures":{"default":")") +
                   std::string(texture) + R"("}}}})";
        };
        const auto stockPlayer = player("stock"), packPlayer = player("pack");
        const std::string geometryPath = "models/entity/test.geo.json";
        const char* stockGeometry =
            R"({"geometry.humanoid.custom":{"bones":[{"name":"rightarm","pivot":[5,22,0]}]},
            "geometry.humanoid.customSlim":{"bones":[{"name":"rightarm","pivot":[4,22,0]}]},
            "geometry.elytra":{"bones":[{"name":"left_wing","pivot":[5,23,2]}]}})";
        const char* packGeometry =
            R"({"geometry.humanoid.custom":{"bones":[{"name":"rightarm","pivot":[15,22,0]}]},
            "geometry.humanoid.customSlim":{"bones":[{"name":"rightarm","pivot":[14,22,0]}]},
            "geometry.elytra":{"bones":[{"name":"left_wing","pivot":[15,23,2]}]}})";
        const char* stockController = R"({"render_controllers":{"controller.render.test_player":
            {"geometry":"Geometry.default","textures":["Texture.default"]}}})";
        const char* packController = R"({"render_controllers":{"controller.render.test_player":
            {"geometry":"Geometry.default","textures":["Texture.default"],"part_visibility":[{"rightarm":false}]}}})";
        const char* stockArmor = R"({"minecraft:attachable":{"description":{"identifier":"minecraft:elytra",
            "geometry":{"default":"geometry.elytra"},"textures":{"default":"stock_elytra"}}}})";
        const char* packArmor = R"({"minecraft:attachable":{"description":{"identifier":"minecraft:elytra",
            "geometry":{"default":"geometry.humanoid.custom"},"textures":{"default":"pack_elytra"}}}})";
        Write(base + "/entity/player.json", stockPlayer);
        Write(base + "/" + geometryPath, stockGeometry);
        Write(base + "/render_controllers/test.json", stockController);
        Write(base + "/attachables/elytra.json", stockArmor);
        auto& overlays = selftest::G().serverPacks;
        overlays.Clear();
        entity::EntityAssets sync(overlays, selftest::G().materials);
        sync.Configure(base);
        const auto overlay = MakeZip(
            directory + "/rig.mcpack",
            {{"entity/player.json", packPlayer},
             {geometryPath.c_str(), packGeometry},
             {"render_controllers/test.json", packController},
             {"attachables/elytra.json", packArmor},
             {"materials/entity.material",
              R"({"materials":{"test_player:entity_alphatest":{"+states":["Blending"],"blendSrc":"SourceAlpha","blendDst":"One"}}})"}});
        overlays.SetRoot(directory + "/mounted");
        overlays.Replace({{overlay, "player-rig-test", ""}});
        sync.SyncOverlays();
        entity::EntityAssets async(overlays, selftest::G().materials);
        for (int i = 0; i < 500 && !async.ConfigureAsync(base); ++i)
            Pause(10);
        t.Check(async.Current(), "the background asset load publishes the mounted stack");
        for (const auto* assets : {&sync, &async}) {
            for (const bool native : {false, true}) {
                const auto* definition = assets->Entity("minecraft:player", native);
                const auto* controller = assets->RenderController("controller.render.test_player", native);
                const auto* geometry = assets->Geometry("geometry.humanoid.custom", native);
                const auto* slim = assets->Geometry("geometry.humanoid.customSlim", native);
                const auto* wings = assets->Geometry("geometry.elytra", native);
                t.Check(definition && definition->textures.at("default") == (native ? "stock" : "pack"),
                        "player definition follows the selected animation mode");
                t.Check(controller && controller->parts.empty() == native,
                        "a pack's visibility rules only affect the pack rig");
                t.Check(geometry && !geometry->bones.empty() &&
                            geometry->bones.front().pivot.x == (native ? 5 : 15) && slim &&
                            !slim->bones.empty() && slim->bones.front().pivot.x == (native ? 4 : 14) &&
                            wings && !wings->bones.empty() &&
                            wings->bones.front().pivot.x == (native ? 5 : 15),
                        "the selected rig controls the arm, slim arm and wing pivots");
                using Blend = entity::MaterialInfo::Blend;
                t.Check(assets->Material("test_player", native).blend ==
                            (native ? Blend::AlphaTest : Blend::Additive),
                        "a pack cannot replace the stock rig's material");
            }
        }
        attachable::Attachables attachables([](const std::string&, Texture&) {
            return false;
        });
        attachables.Configure(base);
        std::string geometry, texture;
        t.Check(attachables.ArmorInfo("minecraft:elytra", geometry, texture) && texture == "pack_elytra",
                "the classic armor lookup includes the mounted pack");
        t.Check(attachables.ArmorInfo("minecraft:elytra", geometry, texture, true) &&
                    geometry == "geometry.elytra" && texture == "stock_elytra",
                "the stock wing binding does not reuse the pack's cached armor entry");
        overlays.Clear();
        sync.SyncOverlays();
        const auto* restored = sync.Entity("minecraft:player");
        t.Check(restored && restored->textures.at("default") == "stock",
                "the classic rig reverts to the stock definition on pack removal");
    }
}

namespace perlin::selftest {
    int PackManagerTest() {
        Checker t("pack_manager_test");
        TempDataDir data;
        const std::string packs = paths::DataDir() + "/texturepacks";
        const std::string shaders = paths::DataDir() + "/shaderpacks";

        PlayerRigAssets(t, data.Path().string() + "/player-rig");

        {
            Rig r;
            r.options.texturePacks = {"a"};
            r.manager.CommitTexturePacks({"a"});
            t.Equal(r.reloaded, 0, "committing an unchanged stack reloads nothing");

            r.manager.CommitTexturePacks({"a", "b"});
            t.Equal(r.reloaded, 1, "committing a changed stack reloads resources once");
            t.Check(r.options.texturePacks == std::vector<std::string>({"a", "b"}),
                    "options record the new stack");

            r.manager.CommitTexturePacks({});
            t.Equal(r.reloaded, 2, "clearing the stack reloads again");
            t.Check(r.options.texturePacks.empty(), "options record the empty stack");
        }
        {
            Rig r;
            r.options.texturePacks = {"missing_pack_that_does_not_exist"};
            r.manager.ApplyTexturePacks();
            t.Equal(r.reloaded, 1, "a missing pack still completes the reload with default textures");
            t.Check(!selftest::G().texturePack.Active(), "missing pack leaves no active layer");

            Write(packs + "/real/pack.mcmeta", "{}");
            Write(packs + "/real/assets/minecraft/textures/block/probe.png", "x");
            r.options.texturePacks = {"real"};
            r.modPacks = {"also_missing"};
            r.manager.ApplyTexturePacks();
            t.Equal(r.reloaded, 2, "mod packs are appended to the stack without breaking the reload");
        }
        {
            Rig r;
            r.options.shaderPack = "does_not_exist";
            r.manager.ApplyShaderPack();
            t.Check(r.manager.JavaPackPending().empty(), "a missing shader pack leaves nothing pending");

            Write(shaders + "/javapack/shaders/final.fsh", "void main(){}");
            r.options.shaderPack = "javapack";
            r.manager.ApplyShaderPack();
            t.Check(r.manager.JavaPackPending() == shaders + "/javapack",
                    "a java shader pack is deferred until blocks load");

            r.options.shaderPack.clear();
            r.manager.ApplyShaderPack();
            t.Check(r.manager.JavaPackPending().empty(), "clearing the shader pack clears the pending pack");
        }
        {
            Rig r;
            Write(shaders + "/startuppack/shaders/final.fsh", "void main(){}");
            r.options.shaderPack = "startuppack";
            r.manager.PollJavaPack(nullptr);
            t.Check(r.manager.JavaPackPending().empty(), "polling without a renderer does nothing");
            t.Check(r.manager.ShaderPackState() == packs::PackManager::ShaderState::Loading,
                    "the shader pack is not ready before anything can draw");
        }
        {
            Rig r;
            t.Check(!r.manager.TakeLevelUnloadPending(), "no unload pending initially");
            r.manager.RequestLevelUnload();
            t.Check(r.manager.TakeLevelUnloadPending(), "requested unload is reported");
            t.Check(!r.manager.TakeLevelUnloadPending(), "unload request is consumed once");

            selftest::G().serverPacks.Clear();
            r.manager.UnloadServerPacks(false);
            t.Check(!r.manager.TakeLevelUnloadPending(), "no server packs means no deferred unload");
            selftest::G().serverPacks.SetRoot(paths::DataDir() + "/serverpacks");
            selftest::G().serverPacks.Replace(
                {{MakeZip(paths::DataDir() + "/zips/server.zip"), "serverpack", "key"}});
            t.Check(selftest::G().serverPacks.HasServerPacks(), "a server pack is mounted");
            r.manager.UnloadServerPacks(false);
            t.Check(r.manager.TakeLevelUnloadPending(),
                    "server packs defer the unload to the level boundary");

            r.hudState.health = 5;
            r.manager.UnloadServerPacks(true);
            t.Equal(r.levelScreensReset, 1, "leaving resets level screens");
            t.Equal(r.stopHeld, 1, "leaving stops held-build");
            t.Check(!selftest::G().serverPacks.HasServerPacks(), "leaving clears mounted server packs");
            t.Check(r.hudState.health != 5, "leaving resets the hud state");
            t.Check(!r.levelRenderer, "leaving without a renderer does not recreate a level renderer");
        }
        {
            Rig r;
            r.options.hotReload = false;
            r.options.texturePacks = {"hot"};
            Write(packs + "/hot/a.txt", "one");
            for (int i = 0; i < 3; i++) {
                r.manager.PollHotReload();
                Pause(600);
            }
            t.Equal(r.reloaded, 0, "hot reload off never reloads");

            r.options.hotReload = true;
            r.manager.PollHotReload();
            Pause(600);
            r.manager.PollHotReload();
            Pause(600);
            r.manager.PollHotReload();
            Pause(600);
            r.manager.PollHotReload();
            Pause(600);
            t.Equal(r.reloaded, 0, "first stamp and an unchanged tree do not reload");

            Write(packs + "/hot/a.txt", "two, now longer");
            for (int i = 0; i < 4; i++) {
                r.manager.PollHotReload();
                Pause(600);
            }
            t.Check(r.reloaded >= 1, "a changed pack tree triggers a reload");
            const int after = r.reloaded;
            for (int i = 0; i < 4; i++) {
                r.manager.PollHotReload();
                Pause(600);
            }
            t.Equal(r.reloaded, after, "no further reloads after the change settles");
        }
        return t.Finish();
    }
}
