#include "client/features/worldview/LevelPass.hpp"
#include "client/features/interaction/PlayerInteraction.hpp"
#include "client/systems/attachable/AnimationStyle.hpp"
#include "client/systems/attachable/BedrockHandAnimation.hpp"
#include "client/systems/diagnostics/FrameProfiler.hpp"
#include "client/systems/entity/ArmSkin.hpp"
#include "util/Clock.hpp"
#include "util/Log.hpp"
#include "util/Env.hpp"
#include "util/SimClock.hpp"

#include <cmath>

namespace perlin::worldview {
    using detail::Clock;

    LevelPass::LevelPass(Deps d)
        : uiAssets(d.uiAssets), modHost(d.modHost), replayStudio(d.replayStudio), options(d.options),
          renderer(d.renderer), levelRenderer(d.levelRenderer), handRenderer(d.handRenderer),
          entityRenderer(d.entityRenderer), camera(d.camera), player(d.player),
          cameraDetached(d.cameraDetached), loop(d.loop), previewEntitiesSpawned(d.previewEntitiesSpawned),
          replayCtl(d.replayCtl), session(d.session), deathOpen(std::move(d.deathOpen)),
          requestQuit(std::move(d.requestQuit)), headless(std::move(d.headless)),
          rayScene(d.palette, d.lights) {}

    void LevelPass::RenderLevel(FrameContext& f) {
        auto& frameStart = f.frameStart;
        auto& live = f.live;
        auto& frustum = f.frustum;
        auto& params = f.params;
        auto& previewLevel = loop->previewLevel;
        auto& previewShot = loop->previewShot;
        auto& previewWait = loop->previewWait;
        auto& previewShotFrames = loop->previewShotFrames;
        auto& previewReadyAt = loop->previewReadyAt;
        auto& previewLastMeshed = loop->previewLastMeshed;
        frame::Profiler::Get().AddToAverage(
            frame::Profiler::Logic,
            std::chrono::duration<double, std::milli>(Clock::now() - frameStart).count());
        renderer->BeginFrame(params);
        const auto updateRayVolume = [&](const Level& level) {
            if (renderer->WantsRayVolume() && levelRenderer->Blocks().Complete()) {
                frame::ProfileScope p(frame::Profiler::RayVolume);
                const auto& blocks = levelRenderer->Blocks();
                const auto& materials = blocks.RayMaterials();
                renderer->SetRayMaterials(blocks.CacheIdentity(), materials.Count(), materials.Bytes());
                rayScene.Update(*renderer, level, blocks, params.cameraPosition[0], params.cameraPosition[1],
                                params.cameraPosition[2]);
            } else
                rayScene.Reset();
        };
        if (!live && !previewLevel)
            rayScene.Reset();
        if (levelRenderer) {
            using Pace = LevelRenderer::BuildPace;
            levelRenderer->SetBuildPace(replayStudio.Exporting() ? Pace::Export
                                        : headless && headless() ? Pace::Unattended
                                                                 : Pace::Smooth);
        }
        if (live) {
            {
                frame::ProfileScope p(frame::Profiler::LevelUpdate);
                levelRenderer->Update(&live->NetLevel(), camera.x, camera.z, frustum, f.dimension);
            }
            updateRayVolume(live->NetLevel());
            {
                frame::ProfileScope p(frame::Profiler::LevelRender);
                levelRenderer->Render(frustum, camera.x, camera.z);
            }
        } else if (previewLevel) {
            {
                frame::ProfileScope p(frame::Profiler::LevelUpdate);
                levelRenderer->Update(previewLevel.get(), camera.x, camera.z, frustum, f.dimension);
            }
            updateRayVolume(*previewLevel);
            {
                frame::ProfileScope p(frame::Profiler::LevelRender);
                levelRenderer->Render(frustum, camera.x, camera.z);
            }
            if (!previewShot.empty() && previewShotFrames < 0) {
                const size_t meshed = levelRenderer->MeshedChunks();
                if (meshed != previewLastMeshed) {
                    previewLastMeshed = meshed;
                    previewReadyAt = frameStart;
                }
                if (std::chrono::duration<double>(frameStart - previewReadyAt).count() > previewWait) {
                    renderer->RequestScreenshot(previewShot);
                    previewShotFrames = 0;
                }
            } else if (previewShotFrames >= 0 && ++previewShotFrames > 6) {
                Log("preview", "screenshot saved, meshed chunks {}", levelRenderer->MeshedChunks());
                MeshProfilePrint();
                levelRenderer->PrintLoadProfile();
                if (const char* bench = PERLIN_ENV("PERLIN_MESHBENCH"))
                    levelRenderer->BenchmarkMeshing(*previewLevel, std::atoi(bench));
                requestQuit();
            }
        }
    }

    void LevelPass::HandleLiveScreenshot(FrameContext& f) {
        auto& frameStart = f.frameStart;
        auto& live = f.live;
        auto& startedAt = loop->startedAt;
        if (!live)
            return;
        static const char* shot = PERLIN_ENV("PERLIN_LIVE_SHOT");
        static const char* swingAt = PERLIN_ENV("PERLIN_LIVE_SWING");
        const double t = std::chrono::duration<double>(frameStart - startedAt).count();
        if (swingAt && !swung && t > std::atof(swingAt)) {
            swung = true;
            handRenderer.Attack(modHost.ModHand(), true);
            live->Actions().SendSwingArm("attack");
        }
        if (shot) {
            const std::string spec = shot;
            const size_t at = spec.rfind('@');
            const double when = at == std::string::npos ? 20.0 : std::atof(spec.c_str() + at + 1);
            if (!shotDone && t > when) {
                shotDone = true;
                renderer->RequestScreenshot(spec.substr(0, at));
            } else if (shotDone && ++shotFrames > 8) {
                requestQuit();
            }
        }
    }

    void LevelPass::RenderHand(FrameContext& f) {
        auto& frameStart = f.frameStart;
        auto& dt = f.dt;
        auto& live = f.live;
        auto& worldTicks = f.worldTicks;
        const float partial = f.handPartial;
        auto& handViewEffect = f.handViewEffect;
        auto& dyn = f.dyn;
        auto& params = f.params;
        auto& fpSelf = f.fpSelf;
        (void)loop->startedAt;
        auto& preview = loop->preview;
        auto& handSky = loop->handSky;
        auto& handBlock = loop->handBlock;
        if ((live || preview) && !f.bedrockSleepTime &&
            (!replayCtl.Playing() || replayCtl.cameraMode == replay::CameraMode::Follow) &&
            camera.mode == PerspectiveMode::FirstPerson && !cameraDetached && options.showHud &&
            interaction::SessionGameMode(live) != ui::GameMode::Spectator && !deathOpen() &&
            !uiAssets.VanillaRoot().empty()) {
            const auto resources = entityRenderer.Resources();
            HandRenderer::FrameIn handFrame;
            handFrame.owner = fpSelf ? &*fpSelf : nullptr;
            handFrame.resources = &resources;
            handFrame.javaEdition = live && live->gameEdition() == SessionEdition::Java;
            handFrame.bedrockAnimations = options.bedrockAnimations;
            handFrame.armHurtColor = entity::ArmHurtColor(options.bedrockAnimations, options.entityDamageTint,
                                                          loop->damage.Active());
            handFrame.equippedOffhand = player.Equipped().offhand.name;
            if (live && !handFrame.javaEdition && handFrame.bedrockAnimations) {
                handFrame.map = [this, live](int64_t id) -> HandRenderer::FrameIn::MapPaper {
                    auto map = live->Map(id);
                    if ((!map || map->pixels.empty()) && !live->IsReplay())
                        live->RequestMapIfMissing(id);
                    if (!map)
                        return {};
                    return {
                        entityRenderer.MapTexture(id, map->width, map->height, map->pixels, map->revision),
                        std::move(map->markers)};
                };
            }
            handFrame.spinAttack = fpSelf && fpSelf->Has(entity::flag::SpinAttack);
            handFrame.lifeSeconds = f.gameSeconds;
            if (fpSelf && handFrame.bedrockAnimations) {
                const auto now = SimClock::Now();
                handFrame.spearRecoil = entity::bedrock::SpearRecoilOffset(fpSelf->spearRecoil.Age(now));
                handFrame.offhandSpearRecoil =
                    entity::bedrock::SpearRecoilOffset(fpSelf->offhandSpearRecoil.Age(now));
            }
            handFrame.partial = partial;
            handFrame.aspect = camera.aspect;
            handFrame.yaw = camera.yaw - 90.0f;
            handFrame.pitch = -camera.pitch;
            {
                const int sky = std::clamp(handSky, 0, 15);
                int blk = std::clamp(handBlock, 0, 15);
                if (!dyn.empty())
                    blk = std::max(blk, static_cast<int>(dynlight::LevelAt(
                                            dyn, glm::dvec3(camera.x, camera.y, camera.z))));
                const uint8_t* px = params.lightmap + (static_cast<size_t>(sky) * kLightmapSize + blk) * 4;
                handFrame.light = {px[0] / 255.0f, px[1] / 255.0f, px[2] / 255.0f};
            }
            handFrame.viewEffect = handViewEffect;
            handFrame.skins3d = options.skins3d;
            const LoadedSkin* handSkin = nullptr;
            if (session) {
                const LoadedSkin& live = session->Skin();
                if (liveHandSkin.skinId != live.skinId || liveHandSkin.slimArms != live.slimArms) {
                    liveHandSkin = live;
                    ValidateSkinAlpha(liveHandSkin.skinRgba, liveHandSkin.skinWidth, liveHandSkin.skinHeight,
                                      false);
                }
                handSkin = &liveHandSkin;

                if (replayCtl.Playing()) {
                    for (const auto& tp : session->ServerUi().PlayerList()) {
                        if (!tp.skin || tp.skin->skinRgba.empty() || tp.name != replayCtl.Meta().playerName)
                            continue;
                        if (replayHandSerial != tp.skin->serial) {
                            replayHandSerial = tp.skin->serial;
                            replayHandSkin = LoadedSkin{};
                            replayHandSkin.skinWidth = tp.skin->skinWidth;
                            replayHandSkin.skinHeight = tp.skin->skinHeight;
                            replayHandSkin.skinRgba = tp.skin->skinRgba;
                            replayHandSkin.slimArms = tp.skin->slim;
                            replayHandSkin.skinId = "replay-" + std::to_string(tp.skin->serial);
                        }
                        handSkin = &replayHandSkin;
                        break;
                    }
                } else if (const auto worn = session->ServerUi().OwnSkin()) {
                    if (serverHandSerial != worn->serial) {
                        serverHandSerial = worn->serial;
                        serverHandSkin = entity::ArmSkin(*worn);
                    }
                    if (serverHandSkin)
                        handSkin = &*serverHandSkin;
                }

                handFrame.skin = handSkin;
                handFrame.skinSerial =
                    std::hash<std::string>{}(handSkin->skinId) * 2 + (handSkin->slimArms ? 1 : 0);
                handFrame.slimArm = handSkin->slimArms;
                handFrame.leftSleeve = options.skinParts.leftSleeve;
                handFrame.rightSleeve = options.skinParts.rightSleeve;
            }
            const auto& settings = modHost.ModHand();
            if (settings.viewBobbing && settings.bobHand)
                handFrame.breathingBob =
                    0.5f * std::sin(glm::radians(static_cast<float>(std::fmod(f.gameSeconds, 8.0)) * 45.0f));
            if (fpSelf && !fpSelf->serverAnimations.empty() &&
                handRenderer.WantsRig(handFrame.bedrockAnimations, settings)) {
                const HandRenderer::RigState rs = handRenderer.Rig(partial);
                fpSelf->mainHand = rs.main;
                fpSelf->offHand = settings.showOffhand ? rs.off : std::string();
                fpSelf->javaEdition = handFrame.javaEdition;
                entity::EntityRenderer::FrameIn fin;
                fin.bedrockAnimations = options.bedrockAnimations;
                fin.damageTint = options.entityDamageTint;
                fin.time = f.gameSeconds;
                fin.replay = replayCtl.Playing();
                fin.paused = f.localPaused && !fin.replay;
                fin.javaProtocol =
                    f.live && f.live->gameEdition() == SessionEdition::Java ? f.live->ServerProtocol() : 0;
                fin.bedrockOffhandParity = f.live && f.live->BedrockOffhandParity();
                if (fin.replay)
                    fin.time = replayCtl.TimeMs() / 1000.0;
                fin.dt = fin.replay ? replayStudio.ActorFrameDelta() : fin.paused ? 0.0f : dt;
                fin.partialTick = partial;
                fin.ownSwingDuration = handRenderer.SwingDuration();
                fin.ownUseOffhand = handRenderer.UseOffhandAnim();
                fin.ownParts = options.skinParts;
                fin.camera = {camera.x, camera.y, camera.z};
                fin.firstPerson = true;
                fin.cameraYaw = camera.yaw - 90.0f;
                fin.cameraPitch = -camera.pitch;
                fin.worldTicks = worldTicks;
                entity::EntityRenderer::FpState fps;
                fps.armHurtColor = handFrame.armHurtColor;
                fps.attackTime = rs.attackTime;
                fps.armHeight = rs.armHeight;
                fps.offArmHeight = rs.offArmHeight;
                fps.bob = settings.viewBobbing && settings.bobHand;
                fps.using_ = rs.using_;
                fps.blocking = rs.blocking;
                fps.usedTicks = rs.usedTicks;
                fps.viewEffect = handFrame.viewEffect;
                fps.light = handFrame.light;
                handFrame.mainRigRendered = entityRenderer.RenderFirstPerson(*fpSelf, fin, fps);
            }
            {
                frame::ProfileScope p(frame::Profiler::Hand);
                handRenderer.Render(handFrame, settings);
            }
            {
                int sw = 0, sh = 0;
                renderer->FramebufferSize(sw, sh);
                const bool bedrockScope = handFrame.bedrockAnimations && !handFrame.javaEdition &&
                                          !anim::ClassicFirstPerson(handFrame.bedrockAnimations);
                handRenderer.RenderScope(sw, sh, partial, bedrockScope);
            }
        }
    }
}
