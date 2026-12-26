#include "client/systems/particle/BlockHitEvent.hpp"
#include "client/features/mods/ModTiming.hpp"
#include "client/systems/multiplayer/java/GameSession.hpp"
#include "client/systems/blocks/JavaGrass.hpp"
#include "client/features/worldview/EntityPass.hpp"
#include "client/features/worldview/BlockOutline.hpp"
#include "client/features/worldview/ParticleBlockCache.hpp"
#include "client/features/worldview/SleepingBed.hpp"
#include "client/systems/actor/EntityMotion.hpp"
#include "client/systems/attachable/AnimationStyle.hpp"
#include "client/systems/diagnostics/FrameProfiler.hpp"
#include "client/systems/entity/BlockEntityView.hpp"
#include "client/systems/particle/TerrainTile.hpp"

#include <array>
#include <limits>
#include "util/Clock.hpp"
#include "util/Log.hpp"

namespace perlin::worldview {
    using detail::Clock;

    EntityPass::EntityPass(Deps d)
        : blockPalette(d.blockPalette), uiAssets(d.uiAssets), serverPacks(d.serverPacks),
          debugOverlay(d.debugOverlay), interaction(d.interaction), lightCache(d.lightCache),
          modHost(d.modHost), replayStudio(d.replayStudio), options(d.options), handRenderer(d.handRenderer),
          entityRenderer(d.entityRenderer), weather(d.weather), particles(d.particles),
          dataParticles(d.dataParticles), particleLevel(d.particleLevel), sounds(d.sounds), camera(d.camera),
          player(d.player), replayCtl(d.replayCtl) {}

    void EntityPass::RenderEntities(FrameContext& f, const Stage& stage) {
        auto& live = f.live;
        if (!(live || stage.loop.previewLevel) || uiAssets.VanillaRoot().empty())
            return;
        Level& entityLevel = live ? live->NetLevel() : *stage.loop.previewLevel;
        auto& entities = CollectFrameEntities(f, stage);
        const bool firstPerson = camera.mode == PerspectiveMode::FirstPerson && !f.cameraDetached;
        if (f.self)
            entities.push_back(*f.self);
        FilterEntitiesForReplay(entities);
        // The camera of a spectated actor is inside its head.
        if (const uint64_t watched = live && f.cameraDetached ? live->WatchedActor() : 0) {
            std::erase_if(entities, [watched](const auto& e) {
                return e.runtimeId == watched;
            });
        }
        entity::EntityRenderer::FrameIn ein = BuildEntityFrameIn(f, stage, firstPerson);
        AttachBlockCracks(f, stage, ein);
        AttachEntityLighting(f, stage, entityLevel, ein);
        TickParticles(f, stage, entityLevel, ein, entities);
        {
            frame::ProfileScope p(frame::Profiler::Entities);
            const auto counts = entityRenderer.Render(entities, ein, f.sceneActors);
            f.sceneDrawn = counts.drawn;
            f.sceneConsidered = counts.considered;
        }
        RenderWeather(f, stage);
        frame::ProfileScope p(frame::Profiler::BlockEntities);
        RenderBlockEntityPass(f, stage, ein);
    }

    std::vector<entity::Entity>& EntityPass::CollectFrameEntities(FrameContext& f, const Stage& stage) {
        auto& live = f.live;
        // Drawing is the last use of the snapshot in a frame.
        auto& entities = stage.loop.frameEntities;
        modHost.ApplyModSkins(entities);
        if (player.Gliding()) {
            const glm::dvec3 here(camera.x, camera.y, camera.z);
            entities.erase(std::remove_if(entities.begin(), entities.end(),
                                          [&](const entity::Entity& e) {
                                              return e.type == "minecraft:fireworks_rocket" &&
                                                     glm::distance(e.pos, here) < 6.0;
                                          }),
                           entities.end());
        }
        entityRenderer.ResolveSeats(entities, options.bedrockAnimations);
        for (entity::Entity& e : entities)
            entity::motion::PlaceVehicleModel(e);
        entityRenderer.ResolveTargets(entities, f.partial);
        if (live)
            for (entity::Entity& e : entities)
                if (e.sleeping && e.isPlayer)
                    layInBed(blockPalette.Registry(), live->NetLevel(), e, options.bedrockAnimations);
        return entities;
    }

    void EntityPass::FilterEntitiesForReplay(std::vector<entity::Entity>& entities) {
        if (replayCtl.Playing() && replayStudio.FiltersEntities()) {
            entities.erase(std::remove_if(entities.begin(), entities.end(),
                                          [&](const entity::Entity& en) {
                                              return en.isPlayer ? !replayStudio.ShowsPlayers()
                                                                 : !replayStudio.ShowsEntities();
                                          }),
                           entities.end());
            if (!replayStudio.ShowsNametags())
                for (entity::Entity& en : entities)
                    en.name.clear();
        }
    }

    entity::EntityRenderer::FrameIn EntityPass::BuildEntityFrameIn(FrameContext& f, const Stage& stage,
                                                                   bool firstPerson) {
        auto& dt = f.dt;
        auto& worldTicks = f.worldTicks;
        auto& frustum = f.frustum;
        auto& previewLevel = stage.loop.previewLevel;
        entity::EntityRenderer::FrameIn ein;
        if (const auto ip = modHost.ActiveItemPhysics()) {
            ein.itemPhysics = {ip->spinSpeed, ip->motionInfluence, ip->airDrag, ip->wobble, ip->yOffset};
        }
        if (const auto hurt = modHost.ActiveHurtColor()) {
            const auto channels = [](uint32_t argb) {
                const auto channel = [argb](int shift) {
                    return static_cast<float>((argb >> shift) & 0xFF) / 255.0f;
                };
                return std::array{channel(16), channel(8), channel(0), channel(24)};
            };
            if (hurt->skin) {
                ein.hurtTint.body = channels(hurt->color);
            }
            if (hurt->armor) {
                ein.hurtTint.armor = channels(hurt->armorColor ? hurt->armorColor : hurt->color);
            }
        }
        ein.frameWorkers = f.frameWorkers;
        ein.bedrockAnimations = options.bedrockAnimations;
        ein.bedrockStyle = options.BedrockRendering();
        ein.damageTint = options.entityDamageTint;
        ein.time = f.gameSeconds;
        ein.replay = replayCtl.Playing();
        ein.paused = f.localPaused && !ein.replay;
        if (ein.replay) {
            ein.time = replayCtl.TimeMs() / 1000.0;
            ein.dt = replayStudio.ActorFrameDelta();
            ein.partialTick = static_cast<float>(replayStudio.ActorPartialTick());
        } else {
            ein.dt = ein.paused ? 0.0f : dt;
            ein.partialTick = player.PartialTick();
        }
        {
            const glm::vec3 eyePos = camera.EyePosition();
            ein.camera = {eyePos.x, eyePos.y, eyePos.z};
        }
        ein.firstPerson =
            firstPerson && !(replayCtl.Playing() && replayCtl.cameraMode != replay::CameraMode::Follow);
        {
            const bool packShadows = stage.renderer.PackShadowsActive() && options.shadowEntities;
            ein.blobShadows = options.shadows && !packShadows;
            ein.selfShadow = packShadows;
        }
        ein.ownNametag = options.thirdPersonNametag;
        ein.ownLeftHanded = options.hand.leftHanded;
        ein.nametags = options.showHud || replayCtl.Playing();
        ein.nametagBackground = options.nametagBackground;
        ein.nametagShadow = options.nametagShadow;
        ein.perlinBadges = options.perlinBadges;
        ein.ownPerlinBadge = options.showPerlinBadge;
        if (f.live && f.live->Rules().scoreboardNameTags) {
            ein.javaNameTag = [live = f.live](const entity::Entity& e, bool pointed, bool withinScoreRange,
                                              bool ridden) {
                return java::Of(*live).javaWorld.NameTag(e, pointed, withinScoreRange, ridden);
            };
            if (interaction.aimHit.kind == AimHit::Kind::Entity)
                ein.javaPointedEntity = interaction.aimHit.entity;
        }
        ein.nametagDepth = f.params.frameGen > 1 && !ein.javaNameTag;
        ein.skins3d = options.skins3d;
        {
            std::lock_guard lock(modHost.modAdv.mutex);
            if (mods::OverrideNow() < modHost.modAdv.poseUntil)
                ein.ownPose =
                    glm::vec3(modHost.modAdv.pose.pitch, modHost.modAdv.pose.yaw, modHost.modAdv.pose.roll);
            if (!modHost.modAdv.frameLines.empty() && !(replayStudio.HidesHud()))
                ein.modLines = &modHost.modAdv.frameLines;
        }
        modHost.PrepareModRender(ein);
        ein.capePhysics = options.capePhysics == "shoulder" ? 2 : options.capePhysics == "off" ? 0 : 1;
        describeOwnPlayer(f, ein);
        ein.frustum = &frustum;
        ein.sectionReached = [&renderer = stage.renderer](int sx, int sy, int sz) {
            return renderer.SectionReached(sx, sy, sz);
        };
        ein.cameraYaw = camera.yaw - 90.0f;
        ein.cameraPitch = -camera.pitch;
        if (camera.mode == PerspectiveMode::ThirdPersonFront) {
            ein.cameraYaw += 180.0f;
            ein.cameraPitch = camera.pitch;
        }
        ein.worldTicks = worldTicks;
        if (f.live)
            ein.javaBorder = f.live->WorldBorder();
        {
            int fw = 0, fh = 0;
            replayStudio.FramebufferSizeEffective(fw, fh);
            ein.pixelScale =
                fh > 0 ? 2.0f * std::tan(glm::radians(camera.fov) * 0.5f) / static_cast<float>(fh) : 0.0f;
            ein.lineWidthPx = std::max(2.5f, static_cast<float>(fw) / 1920.0f * 2.5f);
            ein.chunkBorders = debugOverlay.state.chunkBorders;
            ein.hitboxes = debugOverlay.state.hitboxes;
            ein.playerPos = glm::dvec3(camera.x, camera.y - 1.62, camera.z);
        }
        if (interaction.aimHit.kind == AimHit::Kind::Block && (options.showHud || f.preview.showOutline)) {
            ein.bedrockOutline = options.BedrockRendering();
            if (ein.bedrockOutline) {
                if (!f.live && !previewLevel)
                    return ein;
                if (f.live) {
                    if (f.live->Spectator() || f.live->World().DimensionChanging())
                        return ein;
                    if (f.live->Rules().limitsAdventureOutline &&
                        interaction::SessionGameMode(f.live) == ui::GameMode::Adventure) {
                        const auto& hit = interaction.aimHit;
                        const auto id = f.live->NetLevel().GetBlock(hit.bx, hit.by, hit.bz);
                        const auto& held = player.Equipped().held();
                        if (!AdventureOutline(blockPalette.Registry().Name(id), held,
                                              f.live->Player().MayMine()))
                            return ein;
                    }
                }
                const auto& level = f.live ? f.live->NetLevel() : *previewLevel;
                ein.outline = BedrockOutline(
                    interaction.aimHit, level, blockPalette.Registry(), &stage.levelRenderer.Blocks(),
                    f.live ? &f.live->BlockEntities() : nullptr, ein.outlineLo, ein.outlineHi);
                ein.outlineColor = 0xff000000u;
                ein.upscaledOutline = f.params.renderScale < 1.0f;
            } else {
                ein.outline = true;
                ein.outlineLo = interaction.aimHit.boxLo;
                ein.outlineHi = interaction.aimHit.boxHi;
                ein.outlineShape = interaction.aimHit.shape;
            }
            if (const auto color = modHost.ModOutline()) {
                ein.outlineColor = *color;
                ein.outline = ein.outline && (*color >> 24) != 0;
            }
        }
        return ein;
    }

    void EntityPass::describeOwnPlayer(const FrameContext& f, entity::EntityRenderer::FrameIn& ein) const {
        ein.playerModel = f.live ? f.live->Rules().playerModel : PlayerModel::Bedrock;
        ein.bedrockOffhandParity = f.live && f.live->Carried().offhandParity;
        ein.ownParts = options.skinParts;
        if (options.bedrockAnimations && !anim::ClassicThirdPerson(options.bedrockAnimations)) {
            const auto swing = handRenderer.BedrockSwing(f.handPartial);
            // Native first- and third-person poses share the active hand's modified
            // swing clock. The separate spear jab timer ignores Bedrock effects.
            const bool javaJab =
                f.fpSelf && f.fpSelf->javaEdition && !swing.offhand && f.fpSelf->mainHand.ends_with("_spear");
            ein.ownAttackTime = javaJab ? handRenderer.SpearJabProgress(f.handPartial) : swing.progress;
            ein.ownSwingDuration = swing.seconds;
            ein.ownAttackOffhand = swing.offhand;
        } else {
            ein.ownAttackTime = f.fpSelf && f.fpSelf->mainHand.ends_with("_spear")
                                    ? handRenderer.SpearJabProgress(f.handPartial)
                                    : handRenderer.SwingProgress(f.handPartial);
            ein.ownSwingDuration = handRenderer.SwingDuration();
        }
        ein.ownUseOffhand = handRenderer.UseOffhandAnim();
        ein.ownRangedUseTicks = handRenderer.RangedUseTicks(f.handPartial);
        ein.ownConsumeTicks = handRenderer.ConsumeTicks(f.handPartial);
        ein.ownSpyglassScope = handRenderer.Scoping();
        ein.ownUsedItem = handRenderer.UsedItem();
    }

    void EntityPass::AttachBlockCracks(FrameContext& f, const Stage& stage,
                                       entity::EntityRenderer::FrameIn& ein) {
        auto& live = f.live;
        const auto crackAt = [&](int x, int y, int z, int progress) {
            entity::EntityRenderer::FrameIn::Crack crack{x, y, z, progress, {}};
            if (live) {
                std::vector<physics::Box> boxes;
                if (LevelCollision(live->NetLevel(), &stage.levelRenderer.Blocks()).Selection(x, y, z, boxes))
                    for (const physics::Box& b : boxes)
                        crack.boxes.push_back({static_cast<float>(b.x0), static_cast<float>(b.y0),
                                               static_cast<float>(b.z0), static_cast<float>(b.x1),
                                               static_cast<float>(b.y1), static_cast<float>(b.z1)});
            }
            return crack;
        };
        if (live)
            for (const auto& c : live->BlockChanges().Cracks(live->NetLevel())) {
                bool present = false;
                const uint16_t cur = live->NetLevel().GetBlock(c.x, c.y, c.z, present);
                if (present && cur == 0)
                    continue;
                if (!(interaction.localCrack.active && c.x == interaction.localCrack.x &&
                      c.y == interaction.localCrack.y && c.z == interaction.localCrack.z))
                    ein.cracks.push_back(crackAt(c.x, c.y, c.z, c.stage));
            }
        if (interaction.localCrack.active)
            ein.cracks.push_back(crackAt(interaction.localCrack.x, interaction.localCrack.y,
                                         interaction.localCrack.z, interaction.localCrack.stage));
    }

    void EntityPass::AttachEntityLighting(FrameContext& f, const Stage& stage, Level& entityLevel,
                                          entity::EntityRenderer::FrameIn& ein) {
        const bool bedrock = options.BedrockLighting();
        const auto epoch = entityLevel.clearCounter.load(std::memory_order_relaxed);
        if (bedrock != bedrockEntityLighting || entityLightOwner != &entityLevel ||
            epoch != entityLightEpoch) {
            if (entityLightOwner) {
                for (auto& bucket : entityLight)
                    bucket = {};
                for (auto& sample : groundSamples)
                    sample.valid = false;
            }
            entityLightOwner = &entityLevel;
            entityLightEpoch = epoch;
            bedrockEntityLighting = bedrock;
        }
        auto& frameStart = f.frameStart;
        auto& dyn = f.dyn;
        auto& params = f.params;
        // The chunk mesher relights changed chunks on its workers; entity light may lag it by a moment
        // rather than relighting those chunks on the render thread. A video frame cannot.
        const bool exporting = replayStudio.Exporting();
        lightCache.SetDeferRelight(!exporting);
        lightCache.SetUnlimited(exporting);
        ein.groundY = [&](double x, double y, double z) -> double {
            // Repeated blob shadows in an unchanged level need no world lock.
            const int bx = static_cast<int>(std::floor(x)), by = static_cast<int>(std::floor(y)),
                      bz = static_cast<int>(std::floor(z));
            const uint64_t revision = entityLevel.changeCounter.load(std::memory_order_acquire);
            const uint32_t hash = static_cast<uint32_t>(bx) * 73856093u ^
                                  static_cast<uint32_t>(by) * 19349663u ^
                                  static_cast<uint32_t>(bz) * 83492791u;
            auto& sample = groundSamples[hash % groundSamples.size()];
            if (!sample.valid || sample.revision != revision || sample.x != bx || sample.y != by ||
                sample.z != bz) {
                const int found = entityLevel.FindBlockBelowPure(bx, bz, by, [](uint16_t id) {
                    if (id == 0)
                        return false;
                    const physics::BlockShape& sh = LevelCollision::ShapeOf(id);
                    return sh.boxes.size() == 1 && sh.boxes[0].x0 <= 0.001 && sh.boxes[0].y0 <= 0.001 &&
                           sh.boxes[0].z0 <= 0.001 && sh.boxes[0].x1 >= 0.999 && sh.boxes[0].y1 >= 0.999 &&
                           sh.boxes[0].z1 >= 0.999;
                });
                sample = {revision, bx, by, bz, found, true};
            }
            const int top = sample.top;
            return top <= Chunk::MIN_Y - 1 ? -1000.0 : static_cast<double>(top) + 1.0;
        };
        const auto staticLight = [&](const glm::dvec3& p) -> const EntityLightEntry& {
            const int bx = static_cast<int>(std::floor(p.x)), by = static_cast<int>(std::floor(p.y)),
                      bz = static_cast<int>(std::floor(p.z));
            const int64_t key = (static_cast<int64_t>(bx) * 73856093) ^
                                (static_cast<int64_t>(by) * 19349663) ^ (static_cast<int64_t>(bz) * 83492791);
            auto& bucket = entityLight[static_cast<size_t>(key) % entityLight.size()];
            auto* slot = &bucket.front();
            bool hit = false;
            for (auto& candidate : bucket) {
                if (candidate.x == bx && candidate.y == by && candidate.z == bz &&
                    candidate.at != std::chrono::steady_clock::time_point{}) {
                    slot = &candidate;
                    hit = true;
                    break;
                }
                if (candidate.at < slot->at)
                    slot = &candidate;
            }
            auto& entry = *slot;
            if (!hit || exporting || frameStart - entry.at > std::chrono::milliseconds(300)) {
                entry.x = bx;
                entry.y = by;
                entry.z = bz;
                entry.at = frameStart;
                const uint8_t packed =
                    lightCache.At(entityLevel, bx, by, bz, frameStart, stage.levelRenderer.LightingWorkers());
                int sky = std::clamp<int>(ChunkLighting::Result::Sky(packed), 0, 15);
                int blk = std::clamp<int>(ChunkLighting::Result::Block(packed), 0, 15);
                if (sky == 0 && blk == 0) {
                    static const int kN[6][3] = {{0, 1, 0},  {0, -1, 0}, {1, 0, 0},
                                                 {-1, 0, 0}, {0, 0, 1},  {0, 0, -1}};
                    for (const auto& n : kN) {
                        const uint8_t q = lightCache.At(entityLevel, bx + n[0], by + n[1], bz + n[2],
                                                        frameStart, stage.levelRenderer.LightingWorkers());
                        sky = std::max<int>(sky, std::clamp<int>(ChunkLighting::Result::Sky(q), 0, 15));
                        blk = std::max<int>(blk, std::clamp<int>(ChunkLighting::Result::Block(q), 0, 15));
                    }
                }
                const uint8_t* px = params.lightmap + (static_cast<size_t>(sky) * kLightmapSize + blk) * 4;
                entry.colour = {px[0] / 255.0f, px[1] / 255.0f, px[2] / 255.0f};
                entry.sky = sky;
                entry.block = blk;
            }
            return entry;
        };
        ein.light = [&, staticLight, bedrock](const glm::dvec3& p) -> glm::vec3 {
            if (params.fullbright)
                return glm::vec3(1.0f);
            const auto& entry = staticLight(p);
            const int extra =
                dyn.empty() ? 0 : static_cast<int>(dynlight::LevelAt(dyn, p + glm::dvec3(0.0, 0.5, 0.0)));
            if (!bedrock && extra <= entry.block)
                return entry.colour;
            const int block = std::max(entry.block, extra);
            const uint8_t* px =
                params.lightmap + (static_cast<size_t>(entry.sky) * kLightmapSize + block) * 4;
            return {px[0] / 255.0f, px[1] / 255.0f, px[2] / 255.0f};
        };
        ein.lightLevels = [&, staticLight](const glm::dvec3& p) -> glm::ivec2 {
            if (params.fullbright)
                return {15, 15};
            const auto& entry = staticLight(p);
            int block = entry.block;
            if (!dyn.empty())
                block =
                    std::max(block, static_cast<int>(dynlight::LevelAt(dyn, p + glm::dvec3(0.0, 0.5, 0.0))));
            return {std::clamp(block, 0, 15), std::clamp(entry.sky, 0, 15)};
        };
    }

    void EntityPass::RenderBlockEntityPass(FrameContext& f, const Stage& stage,
                                           const entity::EntityRenderer::FrameIn& ein) {
        auto& live = f.live;
        specialBlocks.clear();
        blockEntityDraws.clear();
        stage.levelRenderer.CollectSpecials(camera.x, camera.z, 64.0f, specialBlocks);
        static const BlockEntityStore emptyStore;
        entity::BuildBlockEntityDraws(specialBlocks, live ? live->BlockEntities() : emptyStore, blockPalette,
                                      live ? live->Rules().shulkerLid : physics::ShulkerLidRules{},
                                      ein.partialTick, ein.camera, blockEntityDraws);
        entityRenderer.RenderBlockEntities(blockEntityDraws, ein);
        // Opaque block entities must write depth before the damage overlay.
        if (!ein.cracks.empty())
            entityRenderer.DrawCracks(ein, blockEntityDraws);
    }

    void EntityPass::TickParticles(FrameContext& f, const Stage& stage, Level& entityLevel,
                                   entity::EntityRenderer::FrameIn& ein,
                                   const std::vector<entity::Entity>& entities) {
        auto& dt = f.dt;
        auto& live = f.live;
        const int amount = options.particleAmount;
        const unsigned hidden = particles.SetDensity(amount, options.particleRates);
        dataParticles.SetDensity(!options.packParticles ? 0 : amount);
        particleLevel = &entityLevel;
        particle::WorldAccess pw;
        struct Body {
            glm::dvec3 feet;
            float width, height;
        };
        const auto bodyOf = [&](uint64_t id) -> std::optional<Body> {
            if (id == live->Movement().RuntimeId()) {
                const auto& state = player.State();
                return Body{{state.x, state.y, state.z}, 0.6f, static_cast<float>(state.collisionHeight)};
            }
            entity::Entity target;
            if (live->Entities().Find(id, target))
                return Body{target.pos, target.boxWidth > 0.0f ? target.boxWidth : 0.6f * target.scale,
                            target.boxHeight > 0.0f ? target.boxHeight : 1.8f * target.scale};
            return std::nullopt;
        };
        if (live)
            pw.entityPosition = [&](uint64_t id) -> std::optional<glm::dvec3> {
                if (const auto body = bodyOf(id))
                    return body->feet;
                return std::nullopt;
            };

        pw.level = &entityLevel;
        ParticleBlockCache collisionBlocks(entityLevel);
        pw.solid = [&](int x, int y, int z) {
            const uint16_t id = collisionBlocks.Get(x, y, z);
            if (id == 0)
                return false;
            if (id >= solidById.size())
                solidById.resize(static_cast<size_t>(id) + 256, -1);
            int8_t& s = solidById[id];
            if (s < 0) {
                const physics::BlockShape& sh = LevelCollision::ShapeOf(id);
                s = (sh.boxes.size() == 1 && sh.boxes[0].x0 <= 0.001 && sh.boxes[0].y0 <= 0.001 &&
                     sh.boxes[0].z0 <= 0.001 && sh.boxes[0].x1 >= 0.999 && sh.boxes[0].y1 >= 0.999 &&
                     sh.boxes[0].z1 >= 0.999)
                        ? 1
                        : 0;
            }
            return s == 1;
        };
        pw.light = ein.light;
        if (stage.renderer.JavaPackDrawing())
            pw.lightLevels = ein.lightLevels;
        particle::DataWorld dataWorld;
        dataWorld.solid = pw.solid;
        dataWorld.light = pw.light;
        dataWorld.lightLevels = pw.lightLevels;
        if (bedrockParticles != options.BedrockRendering() || bedrockTotem != options.bedrockAnimations ||
            std::chrono::steady_clock::now() - dataParticleCheck > std::chrono::seconds(2)) {
            bedrockParticles = options.BedrockRendering();
            bedrockTotem = options.bedrockAnimations;
            dataParticleCheck = std::chrono::steady_clock::now();
            auto dirs = serverPacks.Overlays();
            if (bedrockParticles && !uiAssets.VanillaRoot().empty())
                dirs.insert(dirs.begin(), uiAssets.VanillaRoot());
            else if (bedrockTotem && !uiAssets.VanillaRoot().empty())
                dirs.insert(dirs.begin(), uiAssets.VanillaRoot() + "/particles/totem.json");
            dataParticles.Configure(dirs);
        }
        dataParticles.PollConfiguration();
        if (live) {
            size_t javaBudget = 4096;
            for (const session::ParticleEvent& pe : live->Events().TakeParticles()) {
                if (pe.javaCriticalTarget) {
                    const auto id = *pe.javaCriticalTarget;
                    if (const auto body = bodyOf(id))
                        particles.AddJavaCrit(id, body->feet, body->width, body->height, pe.data == 5);

                    continue;
                }

                if (pe.totemTarget) {
                    const auto body = bodyOf(*pe.totemTarget);
                    if (!body || (hidden & (1u << static_cast<unsigned>(particle::Kind::Totem))))
                        continue;
                    // The effect's own offsets of -0.9 to -0.5 fit an origin at the eyes.
                    const glm::dvec3 eyes = body->feet + glm::dvec3(0, body->height * 0.9, 0);
                    if (!options.bedrockAnimations || !options.packParticles ||
                        !dataParticles.Spawn("minecraft:totem_particle", eyes))
                        particles.AddTotem(pe.totemTarget, body->feet, body->width, body->height);
                    continue;
                }

                if (pe.javaBurst) {
                    javaBudget -=
                        particles.SpawnJavaBurst(*pe.javaBurst, static_cast<uint16_t>(pe.data),
                                                 glm::dvec3(camera.x, camera.y, camera.z), javaBudget);
                    continue;
                }
                if (pe.explosion) {
                    if (!dataParticles.SpawnBlockExplosion(*pe.explosion))
                        particles.SpawnBlockExplosion(*pe.explosion);
                    continue;
                }
                const glm::dvec3 at(pe.x, pe.y, pe.z);
                if (pe.event == 0) {
                    if (player.Gliding() && pe.name.contains("firework"))
                        continue;
                    if (!dataParticles.Spawn(pe.name, at, pe.molang))
                        particles.SpawnNamed(pe.name, at);
                } else if (options.packParticles && dataParticles.SpawnBedrockEvent(pe.event, at, pe.data)) {
                    continue;
                } else if (bedrockParticles && pe.event == 0x4014) {
                    particles.Spawn(particle::Kind::Heart, at);
                } else if (const auto hit = particle::DecodeBlockHit(pe.event, pe.data);
                           bedrockParticles && hit) {
                    const glm::ivec3 pos(glm::floor(at));
                    const auto id = blockPalette.InternRuntime(hit->runtimeId);
                    if (id)
                        particles.Crack(pos.x, pos.y, pos.z, hit->face, id);
                } else if (pe.event == 2001 || pe.event == 2021 || pe.event == 16404) {
                    const int bx = static_cast<int>(std::floor(pe.x)),
                              by = static_cast<int>(std::floor(pe.y)),
                              bz = static_cast<int>(std::floor(pe.z));
                    const bool mine =
                        interaction.lastLocalBreak.x == bx && interaction.lastLocalBreak.y == by &&
                        interaction.lastLocalBreak.z == bz &&
                        SimClock::Now() - interaction.lastLocalBreak.at < std::chrono::milliseconds(800);
                    if (!mine)
                        particles.Destroy(bx, by, bz, blockPalette.InternRuntime(pe.data));
                } else {
                    particles.SpawnLevelEvent(pe.event, at, pe.data);
                }
            }
        }

        for (const auto& request : entityRenderer.TakeParticleRequests())
            if (request.levelEvent != 0)
                particles.SpawnLevelEvent(request.levelEvent, request.at, 0);
            else if (!dataParticles.Spawn(request.effect, request.at, {}, request.preScript))
                particles.SpawnNamed(request.effect, request.at);
        frame::ProfileScope particleScope(frame::Profiler::Particles);
        for (int tick = 0; tick < f.viewTicks; ++tick)
            particles.Tick(pw, glm::dvec3(camera.x, camera.y, camera.z));
        particles.UpdateDebris(f.localPaused ? 0.0f : std::min(dt, 0.1f), pw);
        dataParticles.Update(f.localPaused ? 0.0f : std::min(dt, 0.1f), dataWorld);
        particleQuads.clear();
        pw.frustum = ein.frustum;
        particles.Collect(f.partial, pw, particleQuads, hidden);
        fireSprites.clear();
        for (const entity::Entity& burner : entities) {
            if (!(burner.flags & entity::flag::Onfire))
                continue;
            if (burner.flags & entity::flag::FireImmune)
                continue;

            if (burner.isSelf && ein.firstPerson)
                continue;
            entity::EntityRenderer::FrameIn::FireSprite sprite;
            sprite.pos = burner.pos;
            sprite.runtimeId = burner.runtimeId;
            sprite.width = (burner.boxWidth > 0.0f ? burner.boxWidth : 0.6f * burner.scale);
            sprite.height = (burner.boxHeight > 0.0f ? burner.boxHeight : 1.8f * burner.scale);
            bool loaded = false;
            const uint16_t below = entityLevel.GetBlock(static_cast<int>(std::floor(burner.pos.x)),
                                                        static_cast<int>(std::floor(burner.pos.y - 0.5)),
                                                        static_cast<int>(std::floor(burner.pos.z)), loaded);
            if (loaded) {
                const std::string blockName = blockPalette.Registry().Name(below);
                sprite.soul = blockName == "minecraft:soul_sand" || blockName == "minecraft:soul_soil";
            }
            fireSprites.push_back(sprite);
        }
        ein.fire = &fireSprites;
        ein.particles = &particleQuads;
        ein.dataParticles = (amount && options.packParticles) ? &dataParticles : nullptr;
        // Only lighting is needed after simulation. The collision cache is local to this pass.
        dataWorld.solid = {};
        ein.dataWorld = std::move(dataWorld);
        ein.tilePixels = [&blocks = stage.levelRenderer.Blocks()](int tile, std::vector<uint8_t>& rgba) {
            return blocks.TilePixels(tile, rgba);
        };
        ein.worldMap = [live](int64_t id) -> std::optional<entity::EntityRenderer::FrameIn::MapView> {
            if (!live || id < std::numeric_limits<int32_t>::min() || id > std::numeric_limits<int32_t>::max())
                return std::nullopt;
            if (const auto* map = live->ServerUi().Map(static_cast<int32_t>(id)))
                return entity::EntityRenderer::FrameIn::MapView{map->width, map->height, map->pixels,
                                                                map->revision};
            return std::nullopt;
        };
    }

    void EntityPass::RenderWeather(FrameContext& f, const Stage& stage) {
        auto& frameStart = f.frameStart;
        auto& live = f.live;
        auto& rain = f.rain;
        auto& thunder = f.thunder;
        auto& dimension = f.dimension;
        auto& env = f.env;
        auto& startedAt = stage.loop.startedAt;
        auto& previewLevel = stage.loop.previewLevel;
        WeatherRenderer::In wx;
        wx.renderer = &stage.renderer;
        wx.level = live ? &live->NetLevel() : previewLevel.get();
        wx.tints = &stage.levelRenderer.Tints();
        wx.camera = glm::dvec3(f.eye);
        wx.frustum = &f.frustum;
        wx.rain = rain;
        wx.thunder = thunder;
        wx.seconds = std::chrono::duration<double>(frameStart - startedAt).count();
        // Precipitation uses the client simulation clock, not the mutable
        // daylight clock (which can be frozen or changed by /time).
        wx.ticks = replayCtl.Playing() ? replayCtl.TimeMs() / 50.0 : wx.seconds * 20.0;
        wx.lightmap = f.params.lightmap;
        wx.radius = options.fancyGraphics ? 10 : 5;
        wx.light = std::clamp(env.skyLightFactor, 0.0f, 1.0f);
        wx.enabled = live != nullptr && dimension == Dimension::Overworld;
        {
            frame::ProfileScope weatherScope(frame::Profiler::Weather);
            weather.Draw(wx);
        }
        if (wx.enabled && rain > 0.1f && f.params.biomePrecipitation != 0 &&
            f.params.biomePrecipitation != 2) {
            if (wx.seconds >= nextRainSound) {
                nextRainSound = wx.seconds + 3.2;
                sounds.PlayNamed("ambient.weather.rain", wx.camera, std::min(1.0f, rain) * 0.4f, 1.0f, false);
            }
        }
    }

}
