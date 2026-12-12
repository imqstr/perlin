#include "client/systems/player/MovementState.hpp"
#include "client/systems/player/LocalPlayer.hpp"

#include "client/systems/blocks/BlockCollision.hpp"
#include "world/movement/PerlinPowderSnow.hpp"
#include "world/movement/java/1.8.9/Physics.hpp"
#include "world/movement/java/1.12.2/Physics.hpp"
#include "world/movement/PerlinScaffolding.hpp"
#include "world/movement/PerlinSineTable.hpp"
#include "world/movement/PerlinStatusEffect.hpp"
#include "protocol/Packets.hpp"
#include "world/level/block/BlockPalette.hpp"
#include "network/bedrock/PlayerConstants.hpp"
#include "util/Env.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <iostream>
#include <iomanip>
#include <limits>
#include <sstream>
#include <string_view>
#include <utility>
#include "util/Log.hpp"

namespace perlin {
    using namespace player_movement;
    void LocalPlayer::SyncJavaRotation(const Camera& camera) {
        // Another system (a mod, a server camera or the S08 path) moved the camera.
        if (camera.yaw != javaCameraYaw || camera.pitch != javaCameraPitch) {
            javaYaw = camera.yaw - 90.0f;
            javaPitch = BedrockPitch(camera.pitch);
            javaCameraYaw = camera.yaw;
            javaCameraPitch = camera.pitch;
        }
    }

    void LocalPlayer::JavaLook(Camera& camera, float yawDegrees, float pitchDegrees, float degreesPerCount) {
        SyncJavaRotation(camera);
        // Recover the GameSettings slider value: degreesPerCount = (s*0.6+0.2)^3*8*0.15.
        const double wanted = std::clamp(static_cast<double>(degreesPerCount) / 0.15 / 8.0, 1e-9, 1e9);
        const float slider = static_cast<float>(std::clamp((std::cbrt(wanted) - 0.2) / 0.6, 0.0, 1.0));
        const float f = slider * 0.6f + 0.2f;
        const float f1 = f * f * f * 8.0f;
        const double step = static_cast<double>(f1) * 0.15;
        javaLookX += static_cast<double>(yawDegrees) / step;
        javaLookY += static_cast<double>(pitchDegrees) / step;
        const double countX = std::trunc(javaLookX), countY = std::trunc(javaLookY);
        javaLookX -= countX;
        javaLookY -= countY;
        if (countX == 0.0 && countY == 0.0)
            return;
        const float f2 = static_cast<float>(countX) * f1;
        const float f3 = static_cast<float>(countY) * f1;
        javaYaw = static_cast<float>(static_cast<double>(javaYaw) + static_cast<double>(f2) * 0.15);
        javaPitch = static_cast<float>(static_cast<double>(javaPitch) - static_cast<double>(f3) * 0.15);
        javaPitch = std::clamp(javaPitch, -90.0f, 90.0f);
        camera.yaw = javaYaw + 90.0f;
        camera.pitch = -javaPitch;
        javaCameraYaw = camera.yaw;
        javaCameraPitch = camera.pitch;
    }

    void LocalPlayer::TickJava(GameSession& session, const InputManager& input, const Camera& camera,
                               const physics::World& world, const BeforeTick& beforeTick) {
        const bool modern = session.IsJava1122();
        session.TickItemCooldowns();
        // Minecraft.runTick: the controller syncs the held item, received packets are applied
        // (the server's sprint flag), then key bindings, clicks and the held-block controller
        // run before the player entity's update sends its movement packets.
        session.javaPlayer.BeginTick();
        if (const int sprintState = session.javaPlayer.TakeSprintState(); sprintState >= 0)
            sprinting = sprintState != 0;
        if (beforeTick)
            beforeTick();
        previous = state;
        history.clear();
        forcedYaw.reset();
        forcedPitch.reset();
        SyncJavaRotation(camera);
        // EntityPlayerSP.onUpdate is gated by World.isBlockLoaded at the current position.
        // A pending mesh rebuild is not an unloaded chunk; preserve motion and packet cadence.
        if (!world.CollisionColumnPresent(static_cast<int>(std::floor(state.x)),
                                          static_cast<int>(std::floor(state.z))))
            return;
        session.javaPlayer.TickAttackCooldown();
        const bool oldSprint = sprinting, oldSneak = sneaking;
        const bool jump = input.IsDown(Action::Jump);
        const bool sneak = sneakToggle ? sneakLatch : input.IsDown(Action::Sneak);
        const bool sprint =
            sprintToggle ? (sprintLatch || input.InjectedDown(Action::Sprint)) : input.IsDown(Action::Sprint);
        const bool riding = session.Movement().RidingUid() != 0;
        const bool usingItem = itemSlow && input.IsDown(Action::Use) &&
                               (!itemSlowUntil || tickCounter < itemSlowUntil) && !riding;
        const float forward = input.Axis(Action::Forward, Action::Back),
                    strafe = input.Axis(Action::Right, Action::Left);
        const auto vitals = session.GetVitals();
        tooHungryToSprint = vitals.known && vitals.hunger <= 6 && !session.Player().MayFly();
        bool blind = false;
        int jumpBoost = 0, levitation = 0;
        for (const auto& effect : session.GetEffects()) {
            if (effect.id == 15)
                blind = true;
            if (effect.id == 8)
                jumpBoost = effect.amplifier + 1;
            if (modern && effect.id == 25)
                levitation = effect.amplifier + 1;
        }
        const float sprintForward = physics::java189::InputForward(forward, sneak, usingItem);
        const auto updateSprint = modern ? physics::java1122::UpdateSprint : physics::java189::UpdateSprint;
        if (updateSprint(sprinting, javaSprintTicks, sprintTapTicks, prevSneakInput, prevForwardHigh,
                         sprintForward, state.onGround, state.horizontalCollision, sprint, !tooHungryToSprint,
                         usingItem, blind))
            session.javaPlayer.SetSprintingAttribute(sprinting);
        bool flyChanged = sendStartFlying || sendStopFlying;
        if (session.Player().MayFly() && !session.Spectator() && jump && !jumpHeld) {
            if (flyTapTicks > 0) {
                flying = !flying;
                flyChanged = true;
                flyTapTicks = 0;
            } else
                flyTapTicks = 7;
        }
        // EntityPlayer decrements the timer after EntityPlayerSP checks the jump edge.
        if (flyTapTicks > 0)
            --flyTapTicks;
        if (flyChanged && session.javaPlayer.SendAbilities(flying)) {
            flyChanged = false;
            sendStartFlying = sendStopFlying = false;
        }
        // EntityPlayerSP.onLivingUpdate: horse jump charge (isRidingHorse), sent before C05/C0C.
        if (riding && session.javaPlayer.RidingHorse()) {
            if (horseJumpCounter < 0) {
                ++horseJumpCounter;
                if (horseJumpCounter == 0)
                    horseJumpPower = 0.0f;
            }
            if (javaJumpInput && !jump) {
                horseJumpCounter = -10;
                session.javaPlayer.SendHorseJump(static_cast<int>(horseJumpPower * 100.0f));
            } else if (!javaJumpInput && jump) {
                horseJumpCounter = 0;
                horseJumpPower = 0.0f;
            } else if (javaJumpInput) {
                ++horseJumpCounter;
                horseJumpPower = horseJumpCounter < 10
                                     ? static_cast<float>(horseJumpCounter) * 0.1f
                                     : 0.8f + 2.0f / static_cast<float>(horseJumpCounter - 9) * 0.1f;
            }
        } else
            horseJumpPower = 0.0f;
        if (modern && !riding && !session.Spectator()) {
            const auto chest = session.javaInventory.PlayerStack(6);
            if (physics::java1122::CanStartElytra(jump, javaJumpInput, state.onGround, state.vy, flying,
                                                  session.Player().ServerGliding(),
                                                  chest.id == 443 && chest.count > 0, chest.damage))
                session.javaPlayer.SendStartElytra();
        }
        javaJumpInput = jump;
        // EntityPlayerSP.isSneaking: movementInput.sneak && !sleeping.
        const bool asleep = session.Player().Sleeping();
        sneaking = sneak && !asleep;
        swimming = crawling = false;
        gliding = modern && session.Player().ServerGliding() && !flying && !riding && !asleep;
        physics::java189::Controls controls;
        controls.forward = forward;
        controls.strafe = strafe;
        controls.jump = jump;
        controls.sneak = sneak;
        controls.sprint = sprinting;
        controls.flying = flying;
        controls.noClip = session.Spectator();
        controls.usingItem = usingItem;
        // IAttributeInstance: the sprint modifier (0.30000001192092896, operation 2) is applied in
        // double precision and read back as a float by getAIMoveSpeed.
        controls.speed = session.javaPlayer.MovementSpeed();
        controls.flySpeed = session.Player().FlySpeed();
        controls.jumpBoost = jumpBoost;
        controls.depthStrider = session.WaterWalkSpeedEnchant();
        state.yaw = javaYaw;

        std::optional<movement::MoveInput::JavaVehiclePose> vehiclePose;
        entity::Entity mount;
        const bool javaBoatMounted = modern && riding &&
                                     session.Entities().FindUnique(session.Movement().RidingUid(), mount) &&
                                     mount.type == "minecraft:boat";
        const bool driveBoat = javaBoatMounted && session.Movement().RidingAsDriver() && !asleep &&
                               !session.javaWorld.CameraEntity();
        if (!driveBoat)
            javaBoatRuntime = 0;
        if (modern)
            rideSeatKnown = javaBoatMounted;
        if (asleep || session.javaWorld.CameraEntity()) {
            state.vx = state.vy = state.vz = 0;
            sprinting = false;
            if (modern && asleep)
                physics::java1122::ResizePose(state, world, false, true, false);
        } else if (javaBoatMounted) {
            if (driveBoat) {
                const bool newMount =
                    javaBoatRuntime != mount.runtimeId || javaBoatSpawn != mount.spawnSerial;
                if (newMount) {
                    javaBoat = {};
                    javaBoatRuntime = mount.runtimeId;
                    javaBoatSpawn = mount.spawnSerial;
                    javaBoat.vx = mount.vel.x;
                    javaBoat.vy = mount.vel.y;
                    javaBoat.vz = mount.vel.z;
                }
                if (newMount || javaBoatCorrection != mount.javaVehicleCorrectionSerial) {
                    javaBoat.x = mount.pos.x;
                    javaBoat.y = mount.pos.y;
                    javaBoat.z = mount.pos.z;
                    javaBoat.yaw = mount.yaw;
                    javaBoat.pitch = mount.pitch;
                    javaBoat.onGround = mount.onGround;
                    javaBoatCorrection = mount.javaVehicleCorrectionSerial;
                    javaBoat.medium = physics::java1122::SenseBoat(javaBoat, world).medium;
                }
                std::vector<physics::Box> entityBoxes;
                session.Entities().SnapshotJavaCollisionBoxes(session.Movement().RidingUid(), entityBoxes,
                                                              true);
                physics::java189::BorderedWorld bounded(world, session.javaWorld.Border(), state,
                                                        entityBoxes);
                const physics::java1122::BoatControls rowing{
                    input.IsDown(Action::Left) || strafe < 0, input.IsDown(Action::Right) || strafe > 0,
                    input.IsDown(Action::Forward) || forward > 0, input.IsDown(Action::Back) || forward < 0};
                physics::java1122::TickBoat(javaBoat, rowing, bounded);
                if (session.Entities().PredictJavaVehicle(mount.runtimeId, javaBoatCorrection,
                                                          {javaBoat.x, javaBoat.y, javaBoat.z},
                                                          {javaBoat.vx, javaBoat.vy, javaBoat.vz},
                                                          javaBoat.yaw, javaBoat.pitch, javaBoat.onGround)) {
                    vehiclePose = movement::MoveInput::JavaVehiclePose{mount.runtimeId,
                                                                       {javaBoat.x, javaBoat.y, javaBoat.z},
                                                                       javaBoat.yaw,
                                                                       javaBoat.pitch,
                                                                       rowing.Paddles()};
                } else {
                    javaBoatRuntime = 0;
                    javaBoat.x = mount.pos.x;
                    javaBoat.y = mount.pos.y;
                    javaBoat.z = mount.pos.z;
                    javaBoat.yaw = mount.yaw;
                }
            } else {
                javaBoat.x = mount.pos.x;
                javaBoat.y = mount.pos.y;
                javaBoat.z = mount.pos.z;
                javaBoat.yaw = mount.yaw;
            }
            const auto seat = physics::java1122::BoatSeat(javaBoat, session.javaPlayer.PassengerIndex(),
                                                          session.javaPlayer.PassengerCount());
            state.x = seat[0];
            state.y = seat[1];
            state.z = seat[2];
            state.vx = state.vy = state.vz = 0;
            state.hasBox = false;
        } else if (rideLock) {
            state.x = rideX;
            state.y = rideY;
            state.z = rideZ;
            state.vx = state.vy = state.vz = 0;
            state.hasBox = false;
        } else {
            // Interpolation has just advanced for this tick. Use current Java
            // vehicle boxes, not the previous render-frame's Bedrock snapshot.
            std::vector<physics::Box> entityBoxes;
            if (!controls.noClip)
                session.Entities().SnapshotJavaCollisionBoxes(session.Movement().RidingUid(), entityBoxes,
                                                              modern);
            physics::java189::BorderedWorld bounded(world, session.javaWorld.Border(), state, entityBoxes);
            if (modern) {
                physics::java1122::Tick(state, controls, bounded, javaPitch, gliding, levitation);
                physics::java1122::BoostAttachedRockets(state, javaPitch,
                                                        session.javaPlayer.AttachedRocketCount());
            } else
                physics::java189::Tick(state, controls, bounded);
        }
        if (flying && state.onGround && !session.Spectator()) {
            flying = false;
            // Landing may follow a flight toggle in the same tick. Send both transitions.
            flyChanged = !session.javaPlayer.SendAbilities(false);
        }
        jumpHeld = jump;
        prevForwardHigh = sprintForward >= 0.8f;
        prevSneakInput = sneak;
        sneakHeld = sneak;
        sprintHeld = sprint;
        const double horizontal = std::hypot(state.x - previous.x, state.z - previous.z),
                     vertical = state.y - previous.y;
        walkBob.Tick(horizontal, state.onGround && !flying, false, vertical, sneaking);
        tickTravelDistance = std::hypot(horizontal, vertical);
        travelDistance += tickTravelDistance;
        ++tickCounter;
        const int bowTicks = fovBow ? static_cast<int>(std::min<uint64_t>(
                                          tickCounter >= itemUseStart ? tickCounter - itemUseStart : 0, 20))
                                    : -1;
        fov.Tick(JavaMovementFovTarget(controls.speed, session.Player().WalkSpeed(), flying, bowTicks, false,
                                       fovEffectsEnabled ? 1.0f : 0.0f));
        GameSession::MoveInput packet;
        packet.javaPosition = std::array<double, 3>{state.x, state.y, state.z};
        packet.position[0] = static_cast<float>(state.x);
        packet.position[1] = static_cast<float>(state.y);
        packet.position[2] = static_cast<float>(state.z);
        packet.yaw = javaYaw;
        packet.pitch = javaPitch;
        packet.onGround = state.onGround;
        packet.moveX = -strafe;
        packet.moveZ = forward;
        packet.eyeHeight = modern ? physics::java1122::EyeHeight(state, sneaking, asleep, gliding)
                                  : static_cast<float>(sneaking ? physics::java189::kSneakEyeHeight
                                                                : physics::java189::kEyeHeight);
        packet.delta[0] = static_cast<float>(state.vx);
        packet.delta[1] = static_cast<float>(state.vy);
        packet.delta[2] = static_cast<float>(state.vz);
        packet.hasDelta = true;
        if (riding) {
            // MovementInputFromOptions (sneak scales by 0.3 in double) then the 0.98 decay of
            // EntityLivingBase.onLivingUpdate; vanilla strafe is positive to the left.
            float moveStrafe = -strafe, moveForward = forward;
            if (sneak) {
                moveStrafe = static_cast<float>(static_cast<double>(moveStrafe) * 0.3);
                moveForward = static_cast<float>(static_cast<double>(moveForward) * 0.3);
            }
            packet.javaRiding = true;
            packet.javaVehicle = vehiclePose;
            packet.javaStrafe = moveStrafe * 0.98f;
            packet.javaForward = moveForward * 0.98f;
            packet.javaJump = jump;
            packet.javaSneak = sneak;
        }
        if (sprinting)
            packet.flags.push_back(Flag::Sprinting);
        if (sneaking)
            packet.flags.push_back(Flag::Sneaking);
        if (oldSprint != sprinting)
            packet.flags.push_back(sprinting ? Flag::StartSprinting : Flag::StopSprinting);
        if (oldSneak != sneaking)
            packet.flags.push_back(sneaking ? Flag::StartSneaking : Flag::StopSneaking);
        if (flyChanged)
            packet.flags.push_back(flying ? InputFlag::StartFlying : InputFlag::StopFlying);
        // EntityPlayerSP keeps sending its movement packets while asleep.
        if (session.Actions().SendMove(packet)) {
            sendStartFlying = sendStopFlying = false;
        }
        if (tickObserver) {
            physics::Input in;
            in.forward = forward;
            in.strafe = strafe;
            in.jump = jump;
            in.sprint = sprinting;
            in.sneak = sneaking;
            in.flying = flying;
            tickObserver(session.Movement().LastAuthTick(), state, in);
        }
    }

}
