#include "client/features/interaction/PlayerInteraction.hpp"
#include "client/systems/blocks/BlockUse.hpp"
#include "client/systems/blocks/BlockCollision.hpp"
#include "client/systems/player/BlockDestroy.hpp"
#include "world/movement/java/1.8.9/Mining.hpp"
#include "world/movement/java/1.8.9/Physics.hpp"
#include "client/systems/renderer/chunk/ChunkMesher.hpp"
#include "client/systems/sprites/ItemData.hpp"
#include "client/systems/player/AmmoRules.hpp"
#include "client/systems/player/OffhandRules.hpp"
#include "client/systems/player/InteractionRules.hpp"
#include "util/Clock.hpp"
#include "util/Env.hpp"
#include "util/Log.hpp"

#include <algorithm>
#include <cmath>

namespace perlin::interaction {

    Player::Player(Deps d)
        : options(d.options), blockPalette(d.blockPalette), serverBlocks(d.serverBlocks), input(d.input),
          inputManager(d.inputManager), camera(d.camera), player(d.player), entityRenderer(d.entityRenderer),
          handRenderer(d.handRenderer), sounds(d.sounds), audioDirector(d.audioDirector),
          particles(d.particles), levelRenderer(d.levelRenderer), weather(d.weather), rainLevel(d.rainLevel),
          previousRainLevel(d.previousRainLevel), replayPlaying(std::move(d.replayPlaying)),
          dispatchModInteract(std::move(d.dispatchModInteract)),
          vibrateBlockBroken(std::move(d.vibrateBlockBroken)) {}

    void Player::UpdateHotbar(FrameContext& f) {
        auto& live = f.live;
        int newSlot = -1;
        for (int i = 0; i < 9; i++)
            if (inputManager.Pressed(static_cast<Action>(static_cast<int>(Action::Hotbar1) + i)))
                newSlot = i;
        static constexpr int kSpectatorSpeeds[5] = {1, 2, 5, 10, 20};
        // Java spectators never change InventoryPlayer.currentItem: number keys belong to the
        // spectator menu and the wheel changes the local fly speed by 0.005 per event.
        if (live && live->gameEdition() == SessionEdition::Java &&
            SessionGameMode(*live) == ui::GameMode::Spectator) {
            if (newSlot >= 0)
                live->javaScreens
                    .OpenSpectatorMenu(); // GuiSpectator.onHotbarSelected opens the SpectatorMenu
            if (!inputManager.IsDown(Action::Zoom)) {
                scrollAccum += inputManager.Scroll();
                while (scrollAccum >= 1.0f || scrollAccum <= -1.0f) {
                    const int step = scrollAccum > 0.0f ? 1 : -1;
                    scrollAccum -= static_cast<float>(step);
                    live->javaPlayer.AdjustFlySpeed(static_cast<float>(step) * 0.005f);
                }
            }
            return;
        }
        const bool wheelFliesFaster = live && live->gameEdition() == SessionEdition::Bedrock &&
                                      SessionGameMode(*live) == ui::GameMode::Spectator;
        if (!wheelFliesFaster)
            spectatorSpeed = 0;
        // A fractional notch collected in one mode must not leak into another.
        if (previousWheelHotbar != options.mouseWheelHotbar || previousSpectatorWheel != wheelFliesFaster) {
            scrollAccum = 0.0f;
            previousWheelHotbar = options.mouseWheelHotbar;
            previousSpectatorWheel = wheelFliesFaster;
        }
        if (!inputManager.IsDown(Action::Zoom)) {
            scrollAccum += wheelFliesFaster ? inputManager.Scroll() : inputManager.HotbarScroll();
            while (scrollAccum >= 1.0f || scrollAccum <= -1.0f) {
                const int step = scrollAccum > 0.0f ? 1 : -1;
                scrollAccum -= static_cast<float>(step);
                if (wheelFliesFaster) {
                    const int next = std::clamp(spectatorSpeed + step, 0, 4);
                    if (next != spectatorSpeed) {
                        spectatorSpeed = next;
                        live->SendCommand("flyspeed " + std::to_string(kSpectatorSpeeds[next]));
                    }
                    continue;
                }
                const int from = newSlot >= 0             ? newSlot
                                 : javaCtl.hotbarKey >= 0 ? javaCtl.hotbarKey
                                                          : player.Equipped().selected;
                newSlot = ((from - step) % 9 + 9) % 9;
            }
        }
        if (live && live->gameEdition() == SessionEdition::Java) {
            // Minecraft.runTick reads the hotbar keys after the controller reported the held slot.
            if (newSlot >= 0)
                javaCtl.hotbarKey = newSlot;
            return;
        }
        if (newSlot >= 0 && newSlot != player.Equipped().selected) {
            // A selection change cancels ItemInUse; it is not a manual release
            // of a charged weapon and must not trigger a Riptide launch.
            const bool retainUse = repeatAirUse && inputManager.IsDown(Action::Use);
            StopHeldItemUse();
            player.Equipped().selected = newSlot;
            if (!live)
                return;
            // The jab belongs to the previous slot. Server attack cooldowns remain in the inventory.
            if (live->gameEdition() == SessionEdition::Bedrock)
                handRenderer.CancelSpearJab();
            live->Inventory().SelectHotbarSlot(newSlot);

            // The retained input belongs to the hand, not the stack that started it.
            repeatAirUse = retainUse && live->gameEdition() == SessionEdition::Bedrock &&
                           !inputManager.Pressed(Action::Use);
        }
    }

    void Player::UpdateTechnicalBlocks(const ui::HudItem& held, bool creative, GameSession* live) {
        int technical = 0;
        if (creative && !held.Empty()) {
            const std::string heldShort =
                held.name.starts_with("minecraft:") ? held.name.substr(10) : held.name;
            if (heldShort == "barrier")
                technical = BlockLibrary::kBarrier;
            else if (heldShort.starts_with("light_block"))
                technical = BlockLibrary::kLightBlock;
            else if (heldShort == "structure_void")
                technical = BlockLibrary::kStructureVoid;
        }
        if (technical != levelRenderer->Blocks().TechnicalVisible()) {
            levelRenderer->Blocks().SetTechnicalVisible(technical);
            MesherInvalidateCaches();
            if (live)
                live->NetLevel().MarkAllDirty();
        }
    }

    glm::dvec3 Player::AimDirection(const FrameContext& f) const {
        if (javaTickAim)
            return javaTickAim->direction;
        glm::dvec3 forward(targeting::ViewVector(camera.yaw, camera.pitch));
        if (f.live && f.live->gameEdition() == SessionEdition::Java) {
            using namespace physics::java189;
            const float yaw = -(camera.yaw - 90.0f) * .017453292f - 3.1415927f;
            const float pitch = camera.pitch * .017453292f;
            const float cp = -JavaCos(pitch);
            forward = {JavaSin(yaw) * cp, JavaSin(pitch), JavaCos(yaw) * cp};
        }
        float nx = 0.5f, ny = 0.5f;
        const int64_t now = std::chrono::duration_cast<std::chrono::milliseconds>(
                                std::chrono::steady_clock::now().time_since_epoch())
                                .count();
        if (f.width <= 0 || f.height <= 0 || !input.TouchAim(now, nx, ny))
            return forward;
        const double len = glm::length(forward);
        if (len < 1e-9)
            return forward;
        forward /= len;
        glm::dvec3 right = glm::cross(forward, glm::dvec3(0.0, 1.0, 0.0));
        if (glm::length(right) < 1e-6) {
            const double yaw = glm::radians(static_cast<double>(camera.yaw));
            right = glm::dvec3(-std::cos(yaw), 0.0, -std::sin(yaw));
        }
        right = glm::normalize(right);
        const glm::dvec3 up = glm::cross(right, forward);
        const double th = std::tan(glm::radians(static_cast<double>(camera.fov)) * 0.5);
        const double aspect = static_cast<double>(f.width) / static_cast<double>(f.height);
        const double sx = (static_cast<double>(nx) * 2.0 - 1.0) * th * aspect;
        const double sy = (1.0 - static_cast<double>(ny) * 2.0) * th;
        return glm::normalize(forward + right * sx + up * sy);
    }

    void Player::ApplyTouchActions() {
        const auto now = std::chrono::steady_clock::now();
        if (input.TakeTouchTaps() > 0) {
            const Action a = aimHit.kind == AimHit::Kind::Entity ? Action::Attack : Action::Use;
            inputManager.Inject(a);
            inputManager.Hold(a, now + std::chrono::milliseconds(60));
        }
        if (input.TouchHold()) {
            if (touchHoldAction == Action::Count) {
                touchHoldAction =
                    aimHit.kind == AimHit::Kind::None || aimHit.buildAssist ? Action::Use : Action::Attack;
                inputManager.Inject(touchHoldAction);
            }
            inputManager.Hold(touchHoldAction, now + std::chrono::milliseconds(120));
        } else {
            touchHoldAction = Action::Count;
        }
    }

    void Player::UpdateAim(FrameContext& f, bool spectator, bool creative) {
        auto& live = f.live;
        auto& previewLevel = *view.previewLevel;
        auto& frameEntities = *view.entities;
        aimHit = AimHit{};
        float touchX = 0.5f, touchY = 0.5f;
        const int64_t nowMs = std::chrono::duration_cast<std::chrono::milliseconds>(
                                  std::chrono::steady_clock::now().time_since_epoch())
                                  .count();
        const bool touchAim = input.TouchAim(nowMs, touchX, touchY);
        if (input.TouchInteract() && !touchAim)
            return;
        if ((live || previewLevel) && (!spectator || (live && live->gameEdition() == SessionEdition::Java)) &&
            (levelRenderer || javaTickAim)) {
            const int64_t selfUid = live ? live->Movement().SelfUid() : 0;
            const auto ridesSelf = [&](const entity::Entity& e) {
                int64_t vehicle = e.vehicleUid;
                for (int depth = 0; vehicle != 0 && depth < 8; depth++) {
                    if (vehicle == selfUid || (live && vehicle == live->Movement().RidingUid()))
                        return true;
                    const auto it = std::ranges::find_if(frameEntities, [&](const entity::Entity& o) {
                        return o.uniqueId == vehicle;
                    });
                    if (it == frameEntities.end())
                        return false;
                    vehicle = it->vehicleUid;
                }
                return false;
            };
            std::vector<entity::Entity> unridden;
            const bool anyRider = selfUid != 0 && std::ranges::any_of(frameEntities, ridesSelf);
            if (anyRider)
                for (const entity::Entity& e : frameEntities)
                    if (!ridesSelf(e))
                        unridden.push_back(e);
            const std::vector<entity::Entity>& aimEntities = anyRider ? unridden : frameEntities;
            const bool java = live && live->gameEdition() == SessionEdition::Java;
            const auto& aimedItem = player.Equipped().held();
            const bool bedrockSpear = !java && aimedItem.name.ends_with("_spear");
            double entityReach = EntityPickRange(creative);
            if (java)
                entityReach = physics::java189::EntityReach(creative);
            else if (bedrockSpear && !creative)
                entityReach = 4.5;
            const BlockLibrary* blocks = levelRenderer ? &levelRenderer->Blocks() : nullptr;
            const glm::dvec3 eye = javaTickAim ? javaTickAim->eye
                                   : live      ? player.AimEye()
                                               : glm::dvec3(camera.x, camera.y, camera.z);
            const auto pickRules = live ? live->Rules().pick : PickRules::Bedrock;
            const glm::dvec3 look = AimDirection(f);
            aimHit = Raycast(
                live ? live->NetLevel() : *previewLevel, blocks, aimEntities,
                [&](const entity::Entity& e) {
                    const auto hb = entityRenderer.HitBox(e);
                    return glm::vec2(hb.first, hb.second);
                },
                eye, look,
                java ? physics::java189::BlockReach(creative)
                     : PickRange(creative, static_cast<int>(input.ActiveDevice())),
                entityReach, FluidAimFor(aimedItem.name), pickRules,
                live && !java ? player.PartialTick() : 1.0);

            if (const auto face = heldbuild::BridgeFace(look);
                face && !java && !spectator && aimHit.kind == AimHit::Kind::None && !aimedItem.Empty() &&
                aimedItem.blockRuntimeId != 0) {
                const std::vector<entity::Entity> noEntities;
                AimHit below = Raycast(
                    live ? live->NetLevel() : *previewLevel, blocks, noEntities,
                    [](const entity::Entity&) {
                        return glm::vec2(0.0f);
                    },
                    eye, glm::dvec3(0.0, -1.0, 0.0), 2.0, 0.0);
                if (below.kind == AimHit::Kind::Block) {
                    // Keep the downward ray’s contact point for placement and only redirect the face.
                    below.face = *face;
                    below.buildAssist = true;
                    aimHit = below;
                }
            }
        }
        if (PERLIN_ENV("PERLIN_AIM_DEBUG"))
            Log("aim", "kind {} block {},{},{} face {} dist {}", static_cast<int>(aimHit.kind), aimHit.bx,
                aimHit.by, aimHit.bz, aimHit.face, aimHit.distance);
    }

    namespace {
        bool EyeInWater(const physics::World& world, const glm::vec3& eye) {
            const glm::ivec3 cell(glm::floor(eye));
            const auto water = world.Query(cell.x, cell.y, cell.z);
            return water.fluid == 1 && (world.Query(cell.x, cell.y + 1, cell.z).fluid == 1 ||
                                        eye.y < static_cast<float>(cell.y) + water.fluidLevel);
        }

        bool MayStartBreaking(GameSession& live, const ui::HudItem& held, const std::string& blockName) {
            if (live.Spectator() || !live.Player().MayMine())
                return false;
            constexpr int kUseWorldGameMode = 5;
            const auto mode = live.GameType() == kUseWorldGameMode
                                  ? static_cast<ui::GameMode>(live.World().Settings().worldGameMode)
                                  : SessionGameMode(live);
            if (mode == ui::GameMode::Adventure) {
                const bool listed = ListsDestroyableBlock(held.canDestroy, blockName);
                if (held.Empty() || !listed)
                    return false;
            }
            return true;
        }
    }

    void Player::StopBreaking(GameSession* live) {
        if (live && live->gameEdition() == SessionEdition::Java) {
            mining.breaking = false;
            mining.progress = 0.0f;
            return;
        }
        if (mining.breaking && live) {
            live->Actions().SendBreakAction(1, mining.x, mining.y, mining.z, mining.face);
            live->ClearCrack(mining.x, mining.y, mining.z);
        }
        mining.breaking = false;
        mining.progress = 0.0f;
        localCrack.active = false;
    }

    void Player::SwingHand() {
        handRenderer.Swing(options.hand);
        selfSwing++;
    }

    void Player::DropSelected(GameSession& live, bool wholeStack) {
        if (!live.Actions().DropSelected(wholeStack ? 0 : 1) || live.gameEdition() == SessionEdition::Java)
            return;
        SwingHand();
        live.Actions().SendSwingArm("dropitem");
    }

    bool Player::ExtinguishTargetFire(GameSession& live, int x, int y, int z, int face) {
        static constexpr glm::ivec3 offsets[] = {{0, -1, 0}, {0, 1, 0},  {0, 0, -1},
                                                 {0, 0, 1},  {-1, 0, 0}, {1, 0, 0}};
        const auto fire = glm::ivec3{x, y, z} + offsets[face];
        const std::string name = BlockNameAt(live, fire.x, fire.y, fire.z);
        if (name != "minecraft:fire" && name != "minecraft:soul_fire")
            return false;
        live.Actions().SendBreakAction(0, x, y, z, face);
        live.Actions().SendBreakAction(1, x, y, z, face);
        live.NetLevel().SetBlock(fire.x, fire.y, fire.z, 0);
        sounds.PlayBlockEvent(name, "break", glm::dvec3(fire) + 0.5);
        vibrateBlockBroken();
        return true;
    }

    bool Player::TrackCreativeHold(GameSession& live, const ui::HudItem& held) {
        const uint64_t world = live.World().Serial();
        const uint64_t teleport = player.TeleportSerial();
        const int dimension = live.World().DimensionId();
        if (creativeBreakSession != &live || creativeBreakWorld != world ||
            creativeBreakTeleport != teleport || creativeBreakDimension != dimension) {
            heldDestroy.Reset();
            creativeBreakSession = &live;
            creativeBreakWorld = world;
            creativeBreakTeleport = teleport;
            creativeBreakDimension = dimension;
        }
        return live.Player().MayMine() && !live.Spectator() && !live.World().DimensionChanging() &&
               !live.World().Adventure().immutableWorld && !held.name.ends_with("_sword");
    }

    bool Player::BreakCreativeTarget(GameSession& live, helddestroy::Target target) {
        const int x = target.cell.x, y = target.cell.y, z = target.cell.z;
        const int face = target.face;
        bool loaded = false;
        const uint16_t id = live.NetLevel().GetBlock(x, y, z, loaded);
        if (!loaded || id == 0)
            return false;
        if (dispatchModInteract(abi::InteractKind::StartBreak, x, y, z, face, 0))
            return false;
        if (ExtinguishTargetFire(live, x, y, z, face))
            return true;
        if (live.gameEdition() == SessionEdition::Bedrock)
            live.Actions().SendBreakAction(static_cast<uint32_t>(proto::Action::CreativePlayerDestroyBlock),
                                           x, y, z, face);
        live.Actions().SendBreakAction(0, x, y, z, face);
        if (live.ServerAuthoritativeBlockBreaking()) {
            live.Actions().SendBreakAction(27, x, y, z, face);
            live.Actions().SendBreakAction(26, x, y, z, face);
        } else {
            live.Actions().SendBreakAction(2, x, y, z, face);
        }
        FinishBlockBreak(live, x, y, z, blockPalette.Name(id));
        SwingHand();
        if (mining.swingClock > 0.3) {
            mining.swingClock = 0;
            live.Actions().SendSwingArm("mine");
        }
        return true;
    }

    void Player::TickCreativeBreaking(GameSession& live) {
        if (live.gameEdition() == SessionEdition::Java) {
            heldDestroy.Reset();
            TickJavaInput(live);
            return;
        }
        const auto& held = player.Equipped().held();
        if (SessionGameMode(live) != ui::GameMode::Creative || !input.Captured() || input.TextMode() ||
            replayPlaying() || !inputManager.IsDown(Action::Attack) || inputManager.Pressed(Action::Attack) ||
            !TrackCreativeHold(live, held)) {
            heldDestroy.Reset();
            return;
        }
        if (heldDestroy.Tick(player.TickCount() + 1, [&](helddestroy::Target target) {
                return BreakCreativeTarget(live, target);
            }))
            live.EndBlockActionTick();
    }

    void Player::ShowBlockBreak(GameSession& live, int x, int y, int z, const std::string& blockName) {
        if (!blockName.empty())
            sounds.PlayBlockEvent(blockName, "break", glm::dvec3(x + 0.5, y + 0.5, z + 0.5));
        bool loaded = false;
        const uint16_t id = live.NetLevel().GetBlock(x, y, z, loaded);
        if (loaded && id != 0)
            particles.Destroy(x, y, z, id);
        lastLocalBreak = {x, y, z, SimClock::Now()};
    }

    void Player::HitBlock(Mining& target, uint16_t block, const std::string& blockName) {
        particles.Crack(target.x, target.y, target.z, target.face, block);
        if (++target.hitTicks % 4 == 0 && !blockName.empty())
            sounds.PlayBlockEvent(blockName, "hit",
                                  glm::dvec3(target.x + 0.5, target.y + 0.5, target.z + 0.5));
    }

    // How much of the block one tick of mining removes.
    float Player::BreakStep(GameSession& live, const ui::HudItem& held, const std::string& blockName,
                            bool onGround, bool inWater) const {
        if (blockName.empty() || blockName == "minecraft:air")
            return 0.0f;
        destroy::Conditions c;
        c.heldItem = held.Empty() ? std::string() : held.name;
        c.onGround = onGround;
        c.inWater = inWater;
        constexpr int efficiencyEnchantment = 15;
        for (const auto& [id, level] : held.enchants)
            if (id == efficiencyEnchantment)
                c.efficiency = std::max(c.efficiency, level);
        for (const auto& fx : live.GetEffects()) {
            if (fx.id == 3 || fx.id == 26)
                c.haste = std::max(c.haste, fx.amplifier + 1);
            else if (fx.id == 4)
                c.miningFatigue = fx.amplifier + 1;
        }
        return destroy::ProgressPerTick(destroy::Lookup(blockName, serverBlocks.MiningHardness(blockName)),
                                        c);
    }

    void Player::FinishBlockBreak(GameSession& live, int x, int y, int z, const std::string& blockName) {
        ShowBlockBreak(live, x, y, z, blockName);
        vibrateBlockBroken();
        if (live.gameEdition() == SessionEdition::Java) {
            live.javaWorld.PredictBreak(x, y, z);
            live.NetLevel().PrioritizeBreak(x, z);
            return; // Java server supplies changes to dependent blocks.
        }
        live.NetLevel().SetBlock(x, y, z, 0);
        live.NetLevel().PrioritizeBreak(x, z);
        std::vector<std::pair<int, uint16_t>> clearedAbove;
        for (int up = 1; up <= 4; up++) {
            bool aboveLoaded = false;
            const uint16_t aboveId = live.NetLevel().GetBlock(x, y + up, z, aboveLoaded);
            const std::string aboveName = aboveLoaded ? blockPalette.Name(aboveId) : std::string();
            if (aboveName.empty() || !destroy::NeedsSupportBelow(aboveName))
                break;
            live.NetLevel().SetBlock(x, y + up, z, 0);
            clearedAbove.emplace_back(y + up, aboveId);
            if (up == 1 && !destroy::BreaksWholeStack(aboveName))
                break;
        }
        if (!clearedAbove.empty())
            live.NoteBrokenSupport(x, y, z, std::move(clearedAbove));
    }

    void Player::UpdateBlockBreaking(FrameContext& f, const ui::HudItem& held, bool creative) {
        auto& live = f.live;
        const glm::vec3 eye = live ? glm::vec3(player.AimEye()) : glm::vec3(camera.x, camera.y, camera.z);
        const float eyeF[3] = {eye.x, eye.y, eye.z};
        bool& breaking = mining.breaking;
        int& bkx = mining.x;
        int& bky = mining.y;
        int& bkz = mining.z;
        int& bkFace = mining.face;
        float& breakProgress = mining.progress;
        int& breakDelayTicks = mining.delayTicks;
        int& hitTicks = mining.hitTicks;
        double& breakClock = mining.breakClock;
        double& swingClock = mining.swingClock;
        const bool spear = !held.Empty() && held.name.ends_with("_spear");
        const bool attackHeld = inputManager.IsDown(Action::Attack) && !spear;
        const bool attackPressed = inputManager.Pressed(Action::Attack);
        if (attackPressed && (!spear || !usingItem)) {
            const bool offAttack = offhand::AttackOffhand(held, player.Equipped().offhand,
                                                          live && live->BedrockOffhandParity()) &&
                                   aimHit.kind != AimHit::Kind::Block;
            const auto swing = [&] {
                if (offAttack)
                    handRenderer.SwingOffhand();
                else {
                    handRenderer.Attack(options.hand, !creative);
                    if (spear)
                        handRenderer.SpearJab(held.name);
                }
                selfSwing++;
                swingClock = 0;
            };
            const bool bedrockJab = spear && live && live->gameEdition() == SessionEdition::Bedrock;
            if (!bedrockJab)
                swing();
            if (live)
                live->SetAttackOffhand(offAttack);
            if (live) {
                if (!spear)
                    live->Actions().SendSwingArm(aimHit.kind != AimHit::Kind::Block ? "attack" : "mine");
                if (aimHit.kind == AimHit::Kind::None && !spear)
                    live->QueueInputFlag(InputFlag::MissedSwing);
                entity::Entity attacked;
                const bool mobBlocked = aimHit.kind == AimHit::Kind::Entity &&
                                        live->World().Adventure().noPvm &&
                                        live->Entities().Find(aimHit.entity, attacked) && !attacked.isPlayer;
                const bool modIntercepted =
                    aimHit.kind == AimHit::Kind::Entity && !mobBlocked &&
                    dispatchModInteract(abi::InteractKind::Attack, 0, 0, 0, 0, aimHit.entity);
                if (spear && !mobBlocked && !modIntercepted) {
                    const double missDistance = PickRange(creative, static_cast<int>(input.ActiveDevice()));
                    glm::dvec3 point = aimHit.kind == AimHit::Kind::None
                                           ? glm::dvec3(eye) + AimDirection(f) * missDistance
                                           : aimHit.point;
                    const float click[3] = {static_cast<float>(point.x), static_cast<float>(point.y),
                                            static_cast<float>(point.z)};
                    if (live->gameEdition() == SessionEdition::Java) {
                        if (aimHit.kind == AimHit::Kind::Entity)
                            live->Actions().SendAttackEntity(aimHit.entity, eyeF, click);
                        live->Actions().SendSwingArm("attack");
                    } else {
                        const glm::dvec3 direction = AimDirection(f);
                        const float directionF[3] = {static_cast<float>(direction.x),
                                                     static_cast<float>(direction.y),
                                                     static_cast<float>(direction.z)};
                        // Cooldown is reported in the transaction. Only the swing is conditional.
                        const bool onCooldown = live->ItemAttackOnCooldown(held.name);
                        live->Actions().SendSpearAttack(eyeF, directionF);
                        nextBedrockAirUse = f.frameStart + kBedrockAirUseDelay;
                        if (!onCooldown) {
                            swing();
                            live->Actions().SendSwingArm("attack");
                        }
                    }
                } else if (aimHit.kind == AimHit::Kind::Entity && !mobBlocked && !modIntercepted) {
                    const float click[3] = {static_cast<float>(aimHit.point.x),
                                            static_cast<float>(aimHit.point.y),
                                            static_cast<float>(aimHit.point.z)};
                    live->Actions().SendAttackEntity(aimHit.entity, eyeF, click);
                }
                live->SetAttackOffhand(false);
            }
        }
        if (creative) {
            StopBreaking(live);
            breakDelayTicks = 0;
            if (spear) {
                heldDestroy.Reset();
                return;
            }
            if (!live || !(attackHeld || attackPressed) || !TrackCreativeHold(*live, held)) {
                heldDestroy.Reset();
                return;
            }
            std::optional<helddestroy::Target> target;
            if (aimHit.kind == AimHit::Kind::Block)
                target = helddestroy::Target{{aimHit.bx, aimHit.by, aimHit.bz}, aimHit.face};
            if (attackPressed) {
                heldDestroy.Reset();
                if (target && BreakCreativeTarget(*live, *target)) {
                    heldDestroy.BrokeOnPress(player.TickCount(), player.TravelDistance());
                    live->EndBlockActionTick();
                }
            } else {
                heldDestroy.Sample(target, player.TravelDistance(), player.TraveledLastTick());
            }
            return;
        }
        heldDestroy.Reset();
        if (spear) {
            StopBreaking(live);
            breakDelayTicks = 0;
            breakClock = 0.0;
            localCrack.active = false;
            return;
        }
        constexpr double tickSeconds = 0.05;
        if (!attackHeld)
            breakDelayTicks = 0;
        while (breakDelayTicks > 0 && breakClock >= tickSeconds) {
            breakClock -= tickSeconds;
            --breakDelayTicks;
        }
        // The server can finish a break before local prediction. Check the original cell
        // before following the ray through the new hole, including frames with no hit.
        const auto interrupted = [&](uint16_t id, bool loaded) {
            if (loaded && id == mining.targetBlock)
                return false;
            StopBreaking(live);
            breakClock = 0.0;
            breakDelayTicks = 5;
            return true;
        };
        if (live && attackHeld && breaking) {
            bool loaded = false;
            const auto id = live->NetLevel().GetBlock(bkx, bky, bkz, loaded);
            if (interrupted(id, loaded))
                return;
        }
        if (live && attackHeld && !live->World().Adventure().immutableWorld &&
            aimHit.kind == AimHit::Kind::Block) {
            const bool newTarget = !breaking || aimHit.bx != bkx || aimHit.by != bky || aimHit.bz != bkz;
            bool startingAuthoritativeBreak = false;
            if (newTarget && breaking)
                StopBreaking(live);
            if (newTarget && breakDelayTicks == 0 &&
                !dispatchModInteract(abi::InteractKind::StartBreak, aimHit.bx, aimHit.by, aimHit.bz,
                                     aimHit.face, 0)) {
                if (ExtinguishTargetFire(*live, aimHit.bx, aimHit.by, aimHit.bz, aimHit.face)) {
                    live->EndBlockActionTick();
                    breakClock = 0.0;
                    breakDelayTicks = 5;
                } else {
                    bool loaded = false;
                    const auto target = live->NetLevel().GetBlock(aimHit.bx, aimHit.by, aimHit.bz, loaded);
                    if (!loaded || !target)
                        return;
                    const std::string targetName = blockPalette.Name(target);
                    const auto customHardness = serverBlocks.MiningHardness(targetName);
                    if (MayStartBreaking(*live, held, targetName) &&
                        destroy::Lookup(targetName, customHardness).hardness >= 0.0f) {
                        bkx = aimHit.bx;
                        bky = aimHit.by;
                        bkz = aimHit.bz;
                        bkFace = aimHit.face;
                        mining.targetBlock = target;
                        breaking = true;
                        breakProgress = 0.0f;
                        startingAuthoritativeBreak = live->ServerAuthoritativeBlockBreaking();
                        breakClock = customHardness == 0.0f ? tickSeconds : std::min(breakClock, tickSeconds);
                        hitTicks = 0;
                        live->Actions().SendBreakAction(0, bkx, bky, bkz, bkFace);
                    }
                }
            }
            while (breaking && (startingAuthoritativeBreak || breakClock >= tickSeconds)) {
                bool loaded = false;
                const uint16_t id = live->NetLevel().GetBlock(bkx, bky, bkz, loaded);
                if (interrupted(id, loaded))
                    return;
                const std::string blockName = blockPalette.Name(id);
                const auto customHardness = serverBlocks.MiningHardness(blockName);
                const LevelCollision world(live->NetLevel(),
                                           levelRenderer ? &levelRenderer->Blocks() : nullptr);
                const float step =
                    BreakStep(*live, held, blockName, player.State().onGround, EyeInWater(world, eye));
                // StartBreak marks time zero. Only instant breaks can finish in that input.
                // Idle time or time spent on a previous target cannot count towards this block.
                if (startingAuthoritativeBreak && step < 0.99999f) {
                    breakClock = 0.0;
                    live->EndBlockActionTick();
                    break;
                }
                // Chaining one-tick blocks still consumes one tick per block at high frame rates.
                if (breakClock < tickSeconds)
                    break;
                breakClock -= tickSeconds;
                startingAuthoritativeBreak = false;
                SwingHand();
                if (!live->ServerAuthoritativeBlockBreaking())
                    live->Actions().SendBreakAction(18, bkx, bky, bkz, bkFace);
                else
                    live->Actions().SendBreakAction(27, bkx, bky, bkz, bkFace);
                breakProgress += step;
                HitBlock(mining, id, blockName);
                if (breakProgress >= 0.99999f) {
                    live->Actions().SendBreakAction(26, bkx, bky, bkz, bkFace);
                    if (!live->ServerAuthoritativeBlockBreaking())
                        live->Actions().SendBreakAction(2, bkx, bky, bkz, bkFace);
                    FinishBlockBreak(*live, bkx, bky, bkz, blockName);
                    breaking = false;
                    breakProgress = 0.0f;
                    localCrack.active = false;
                    live->ClearCrack(bkx, bky, bkz);
                    SwingHand();
                    // A positive custom hardness cleared in one tick can chain while Attack is held.
                    breakDelayTicks = hitTicks > 1 || customHardness == 0.0f ? 5 : 0;
                } else {
                    localCrack = {breakProgress > 0.0f,
                                  bkx,
                                  bky,
                                  bkz,
                                  std::clamp(static_cast<int>(breakProgress * 10.0f), 0, 9),
                                  std::clamp(breakProgress, 0.0f, 1.0f)};
                }
                live->EndBlockActionTick();
            }
            if (swingClock > 0.3) {
                swingClock = 0;
                live->Actions().SendSwingArm("mine");
            }
        } else if (breaking) {
            StopBreaking(live);
        } else {
            localCrack.active = false;
        }
    }

}
