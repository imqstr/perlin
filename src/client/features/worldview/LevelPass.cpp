#include "client/features/worldview/LevelPass.hpp"
#include "client/features/interaction/PlayerInteraction.hpp"
#include "client/features/worldview/LocalPlayerView.hpp"
#include "client/systems/attachable/BedrockHandAnimation.hpp"
#include "client/systems/diagnostics/FrameProfiler.hpp"
#include "client/systems/entity/ArmSkin.hpp"
#include "util/Clock.hpp"
#include "util/SimClock.hpp"

#include <cmath>

namespace perlin::worldview {
    using detail::Clock;

    LevelPass::LevelPass(Deps d)
        : uiAssets(d.uiAssets), modHost(d.modHost), replayStudio(d.replayStudio), options(d.options),
          handRenderer(d.handRenderer), entityRenderer(d.entityRenderer), camera(d.camera), player(d.player),
          replayCtl(d.replayCtl), unattended(d.unattended), rayScene(d.palette, d.lights) {}

    void LevelPass::RenderLevel(FrameContext& f, const Stage& stage) {
        auto& frameStart = f.frameStart;
        auto& live = f.live;
        auto& frustum = f.frustum;
        auto& params = f.params;
        auto& previewLevel = stage.loop.previewLevel;
        frame::Profiler::Get().AddToAverage(
            frame::Profiler::Logic,
            std::chrono::duration<double, std::milli>(Clock::now() - frameStart).count());
        params.frameWorkers = f.frameWorkers;
        stage.renderer.BeginFrame(params);
        const auto updateRayVolume = [&](const Level& level) {
            if (stage.renderer.WantsRayVolume() && stage.levelRenderer.Blocks().Complete()) {
                frame::ProfileScope p(frame::Profiler::RayVolume);
                const auto& blocks = stage.levelRenderer.Blocks();
                const auto& materials = blocks.RayMaterials();
                stage.renderer.SetRayMaterials(blocks.CacheIdentity(), materials.Count(), materials.Bytes());
                rayScene.Update(stage.renderer, level, blocks, params.cameraPosition[0],
                                params.cameraPosition[1], params.cameraPosition[2]);
            } else
                rayScene.Reset();
        };
        if (!live && !previewLevel)
            rayScene.Reset();
        {
            using Pace = LevelRenderer::BuildPace;
            stage.levelRenderer.SetBuildPace(replayStudio.Exporting() ? Pace::Export
                                             : unattended             ? Pace::Unattended
                                                                      : Pace::Smooth);
        }
        if (live) {
            {
                frame::ProfileScope p(frame::Profiler::LevelUpdate);
                stage.levelRenderer.Update(&live->NetLevel(), camera.x, camera.z, frustum, f.dimension);
            }
            updateRayVolume(live->NetLevel());
            {
                frame::ProfileScope p(frame::Profiler::LevelRender);
                stage.levelRenderer.Render(frustum, camera.x, camera.z);
            }
        } else if (previewLevel) {
            {
                frame::ProfileScope p(frame::Profiler::LevelUpdate);
                stage.levelRenderer.Update(previewLevel.get(), camera.x, camera.z, frustum, f.dimension);
            }
            updateRayVolume(*previewLevel);
            {
                frame::ProfileScope p(frame::Profiler::LevelRender);
                stage.levelRenderer.Render(frustum, camera.x, camera.z);
            }
        }
    }

    bool LevelPass::OwnEyes(const FrameContext& f) const {
        return !f.bedrockSleepTime &&
               (!replayCtl.Playing() || replayCtl.cameraMode == replay::CameraMode::Follow) &&
               camera.mode == PerspectiveMode::FirstPerson && !f.cameraDetached;
    }

    void LevelPass::RenderHand(FrameContext& f, const Stage& stage, bool deathOpen) {
        auto& dt = f.dt;
        auto& live = f.live;
        auto& worldTicks = f.worldTicks;
        const float partial = f.handPartial;
        auto& handViewEffect = f.handViewEffect;
        auto& dyn = f.dyn;
        auto& params = f.params;
        auto& fpSelf = f.fpSelf;
        const bool preview = stage.loop.preview;
        auto& handSky = stage.loop.handSky;
        auto& handBlock = stage.loop.handBlock;
        if ((live || preview) && OwnEyes(f) && options.showHud &&
            interaction::SessionGameMode(live) != ui::GameMode::Spectator && !deathOpen &&
            !uiAssets.VanillaRoot().empty()) {
            const auto resources = entityRenderer.Resources();
            HandRenderer::FrameIn handFrame;
            handFrame.owner = fpSelf;
            handFrame.resources = &resources;
            handFrame.bedrockAnimations = options.bedrockAnimations;
            handFrame.armHurtColor = entity::ArmHurtColor(options.bedrockAnimations, options.entityDamageTint,
                                                          stage.loop.damage.Active());
            if (live) {
                handFrame.map = [this, live](int64_t id) -> HandRenderer::FrameIn::MapPaper {
                    auto map = live->ServerUi().Map(id);
                    if ((!map || map->pixels.empty()) && !live->Observers().replayMode)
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
            if (fpSelf) {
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
            if (live) {
                const LoadedSkin& own = live->Connection().skin;
                if (liveHandSkin.skinId != own.skinId || liveHandSkin.slimArms != own.slimArms) {
                    liveHandSkin = own;
                    ValidateSkinAlpha(liveHandSkin.skinRgba, liveHandSkin.skinWidth, liveHandSkin.skinHeight,
                                      false);
                }
                handSkin = &liveHandSkin;

                if (replayCtl.Playing()) {
                    for (const auto& tp : live->ServerUi().tabPlayers) {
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
                } else if (const auto worn = live->ServerUi().OwnSkin()) {
                    if (serverHandSerial != worn->serial) {
                        serverHandSerial = worn->serial;
                        serverHandSkin = entity::ArmSkin(*worn);
                    }
                    if (serverHandSkin)
                        handSkin = &*serverHandSkin;
                }

                handFrame.skin = handSkin;
                handFrame.leftSleeve = options.skinParts.leftSleeve;
                handFrame.rightSleeve = options.skinParts.rightSleeve;
            }
            const auto& settings = modHost.ModHand();
            if (settings.viewBobbing && settings.bobHand)
                handFrame.breathingBob =
                    0.5f * std::sin(glm::radians(static_cast<float>(std::fmod(f.gameSeconds, 8.0)) * 45.0f));
            if (live && live->Camera().PlayerEffectsEnabled()) {
                handFrame.walkDistance = player.Bob().BedrockDistance(player.PartialTick());
                handFrame.walkSpeed = player.Bob().bedrockSpeed;
            }
            handRenderer.Move(handFrame, settings);
            const bool packPlayer = entityRenderer.PackMovesPlayer();
            if (fpSelf && (packPlayer || !fpSelf->serverAnimations.empty()) &&
                handRenderer.WantsRig(handFrame.bedrockAnimations, settings, packPlayer)) {
                const HandRenderer::RigState rs = handRenderer.Rig(partial);
                fpSelf->mainHand = rs.main;
                fpSelf->offHand = settings.showOffhand ? rs.off : std::string();
                entity::EntityRenderer::FrameIn fin;
                fin.bedrockAnimations = options.bedrockAnimations;
                fin.bedrockStyle = options.BedrockRendering();
                fin.damageTint = options.entityDamageTint;
                fin.time = f.gameSeconds;
                fin.replay = replayCtl.Playing();
                fin.paused = f.localPaused && !fin.replay;
                fin.playerModel = f.live ? f.live->Rules().playerModel : PlayerModel::Bedrock;
                fin.bedrockOffhandParity = f.live && f.live->Carried().offhandParity;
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
                handFrame.packHands = entityRenderer.PackHands();
            }
            {
                frame::ProfileScope p(frame::Profiler::Hand);
                handRenderer.Render(handFrame, settings);
            }
            {
                int sw = 0, sh = 0;
                stage.renderer.FramebufferSize(sw, sh);
                handRenderer.RenderScope(sw, sh, partial, handFrame.bedrockAnimations);
            }
        }
    }

    void LevelPass::RenderFire(const FrameContext& f, const Stage& stage) {
        if (!OwnEyes(f) || !localPlayerBurns(f) || (f.live && !f.live->Camera().PlayerEffectsEnabled()))
            return;
        const BlockLibrary& blocks = stage.levelRenderer.Blocks();
        const BlockAppearance* flames = blocks.LookByName("minecraft:fire");
        std::vector<uint8_t> frame;
        if (!flames || flames->bottom == 0 || !blocks.TilePixels(flames->bottom, frame))
            return;
        const auto fire =
            options.BedrockRendering()
                ? hand::bedrockScreenFire(camera.RelativeView(), camera.yaw - 90.0f, -camera.pitch)
                : hand::javaScreenFire();
        handRenderer.RenderFire(fire, blocks.OwnTilePx(), frame);
    }
}
