#include "client/systems/player/MovementState.hpp"
#include "client/systems/player/LocalPlayer.hpp"
#include "client/systems/player/component/FlightRequest.hpp"
#include "client/systems/player/component/FlightToggleEnabled.hpp"
#include "client/systems/player/component/JumpInput.hpp"
#include "client/systems/player/system/MovementStateTick.hpp"

#include "client/systems/blocks/BlockCollision.hpp"
#include "world/item/Items.hpp"
#include "world/movement/PowderSnow.hpp"
#include "world/movement/java/1.8.9/Physics.hpp"
#include "world/movement/java/1.20.1/Physics.hpp"
#include "world/movement/java/1.12.2/Physics.hpp"
#include "world/movement/Scaffolding.hpp"
#include "world/movement/SineTable.hpp"
#include "world/movement/StatusEffect.hpp"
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
        // The degrees come from whole mouse counts in float; do not lose a count to rounding.
        const auto whole = [](double counts) {
            const double nearest = std::round(counts);
            return std::abs(counts - nearest) < 1e-3 ? nearest : std::trunc(counts);
        };
        const double countX = whole(javaLookX), countY = whole(javaLookY);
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

    std::optional<movement::MoveInput::JavaVehiclePose>
    LocalPlayer::TickJava1201Boat(GameSession& session, const physics::World& world, entity::Entity& mount,
                                  const physics::java1201::BoatControls& input) {
        if (javaBoatRuntime != mount.runtimeId || javaBoatSpawn != mount.spawnSerial) {
            javaBoatMotion = {};
            javaBoatRuntime = mount.runtimeId;
            javaBoatSpawn = mount.spawnSerial;
        }

        physics::State boat;
        boat.x = mount.pos.x;
        boat.y = mount.pos.y;
        boat.z = mount.pos.z;
        boat.vx = mount.vel.x;
        boat.vy = mount.vel.y;
        boat.vz = mount.vel.z;
        boat.yaw = mount.yaw;
        boat.onGround = mount.onGround;

        std::vector<physics::Box> boxes;
        session.Entities().SnapshotJavaCollisionBoxes(mount.uniqueId, boxes, java::Version::Release1201);
        physics::java189::BorderedWorld bounded(world, session.javaWorld.Border(), boat, boxes);
        physics::java1201::TickBoat(boat, javaBoatMotion, bounded, input);

        const java::PositionLook pose{{boat.x, boat.y, boat.z}, boat.yaw, mount.pitch};
        const auto paddles = input.Paddles();
        const glm::dvec3 position{boat.x, boat.y, boat.z};
        if (!java::ValidPositionLook(pose) ||
            !session.Entities().PredictJavaVehicle(mount, position, {boat.vx, boat.vy, boat.vz}, boat.yaw,
                                                   mount.pitch, boat.onGround, paddles)) {
            javaBoatRuntime = 0;
            session.Entities().Find(mount.runtimeId, mount);
            return std::nullopt;
        }

        mount.pos = position;
        mount.yaw = boat.yaw;
        return movement::MoveInput::JavaVehiclePose{mount.runtimeId,
                                                    pose.position,
                                                    pose.yaw,
                                                    pose.pitch,
                                                    paddles,
                                                    mount.spawnSerial,
                                                    mount.javaVehicleCorrectionSerial};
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
            SetSprinting(sprintState != 0);
        if (beforeTick)
            beforeTick();
        previous = state;
        forcedYaw.reset();
        forcedPitch.reset();
        SyncJavaRotation(camera);
        const bool java1201 = session.ServerProtocol() == 763;
        const bool legacy = session.ServerProtocol() == 47;
        const auto endEntityTick = [&] {
            if (legacy)
                session.javaPlayer.EndEntityTick(state.x, state.y, state.z);
        };
        if (legacy && !session.javaPlayer.BeginEntityTick()) {
            endEntityTick();
            return;
        }
        // EntityPlayerSP.onUpdate checks World.isBlockLoaded, but ChunkProviderClient.chunkExists
        // is always true: the player keeps ticking and reporting its position in missing chunks.
        // 1.20.1 does stop there (LocalPlayer.tick, hasChunkAt).
        if (java1201 && !world.CollisionColumnPresent(static_cast<int>(std::floor(state.x)),
                                                      static_cast<int>(std::floor(state.z))))
            return;
        session.javaPlayer.TickAttackCooldown();
        const bool oldSprint = Sprinting(), oldSneak = Sneaking();
        bool sprinting = oldSprint, sneaking = oldSneak;
        // GuiDownloadTerrain releases every key.
        const bool keys = !session.javaPlayer.BehindTerrainScreen();
        const bool jump = keys && input.IsDown(Action::Jump);
        const bool sneak = keys && (sneakToggle ? sneakLatch : input.IsDown(Action::Sneak));
        const bool sprint = keys && (sprintToggle ? (sprintLatch || input.InjectedDown(Action::Sprint))
                                                  : input.IsDown(Action::Sprint));
        const bool riding = session.Movement().RidingUid() != 0;
        // 1.8.9 keeps using the item until runTick releases it, even behind a screen.
        const bool usingItem = itemSlow && (input.IsDown(Action::Use) || legacy) &&
                               (!itemSlowUntil || tickCounter < itemSlowUntil) && !riding;
        const float forward = keys ? input.Axis(Action::Forward, Action::Back) : 0.0f,
                    strafe = keys ? input.Axis(Action::Right, Action::Left) : 0.0f;
        const auto vitals = session.GetVitals();
        tooHungryToSprint = vitals.known && vitals.hunger <= 6 && !session.Player().MayFly();
        physics::java1201::TravelInput travel;
        travel.pitch = javaPitch;
        if (java1201) {
            const auto dimension = session.javaWorld.Dimension1201();
            travel.minimumY = dimension.bottom * 16;
            travel.ultraWarm = dimension.ultraWarm;
            travel.leatherBoots = session.GetArmorItem(3).name == "minecraft:leather_boots";
            travel.soulSpeed = session.SoulSpeedEnchant() > 0;
            travel.swiftSneak = session.SwiftSneakEnchant();
        }

        bool blind = false;
        int jumpBoost = 0, levitation = 0;
        for (const auto& effect : session.GetEffects()) {
            if (effect.id == 25)
                travel.levitation = effect.amplifier + 1;
            if (effect.id == 28)
                travel.slowFalling = true;
            if (effect.id == 30)
                travel.dolphinsGrace = true;

            if (effect.id == 15)
                blind = true;
            if (effect.id == 8)
                jumpBoost = effect.amplifier + 1;
            if (modern && effect.id == 25)
                levitation = effect.amplifier + 1;
        }
        const float sprintForward = physics::java189::InputForward(forward, sneak, usingItem);
        bool sprintChanged;
        if (java1201) {
            physics::java1201::SprintInput intent;
            intent.forward = sprintForward;
            intent.previousSneak = prevSneakInput;
            intent.previousForward = prevForwardHigh;
            intent.key = sprint;
            intent.enoughFood = !tooHungryToSprint;
            intent.usingItem = usingItem;
            intent.blind = blind;
            intent.underwater = state.inWater && physics::java1201::Underwater(state, world);
            intent.riding = riding;

            sprintChanged = physics::java1201::UpdateSprint(state, intent, sprinting, sprintTapTicks);
        } else {
            const auto updateSprint =
                modern ? physics::java1122::UpdateSprint : physics::java189::UpdateSprint;
            sprintChanged = updateSprint(
                sprinting, javaSprintTicks, sprintTapTicks, prevSneakInput, prevForwardHigh, sprintForward,
                state.onGround, state.horizontalCollision, sprint, !tooHungryToSprint, usingItem, blind);
        }

        if (sprintChanged)
            session.javaPlayer.SetSprintingAttribute(sprinting);
        const bool flyingAtTickStart = Flying();
        actors.emplace_or_replace<movement::JumpInput>(self, jump, jump && !jumpHeld);
        movement::setFlag<movement::FlightToggleEnabled>(actors, self,
                                                         session.Player().MayFly() && !session.Spectator());
        ecs::run(version->systems.tick, actors);
        const auto reportFlight = [&] {
            if (actors.all_of<movement::FlightRequest>(self) && session.javaPlayer.SendAbilities(Flying()))
                actors.remove<movement::FlightRequest>(self);
        };
        reportFlight();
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
            if (physics::java1122::CanStartElytra(jump, javaJumpInput, state.onGround, state.vy, Flying(),
                                                  session.Player().ServerGliding(),
                                                  chest.id == 443 && chest.count > 0, chest.damage))
                session.javaPlayer.SendStartElytra();
        }
        javaJumpInput = jump;
        // EntityPlayerSP.isSneaking: movementInput.sneak && !sleeping.
        const bool asleep = session.Player().Sleeping();
        sneaking = sneak && !asleep;
        actors.remove<movement::Swimming, movement::Crawling>(self);
        SetGliding(modern && session.Player().ServerGliding() && !Flying() && !riding && !asleep);
        physics::java189::Controls controls;
        if (java1201 && !Flying() && !riding && !state.onGround && !state.inWater && !travel.levitation &&
            items::find(session.GetArmorItem(1).name).glides) {
            travel.glide = state.gliding || session.Player().ServerGliding();

            if (!travel.glide && jump && !jumpHeld)
                travel.glide = session.javaPlayer.SendStartElytra();
        }

        if (!asleep)
            javaHeadYaw = javaYaw;
        controls.forward = forward;
        controls.strafe = strafe;
        controls.jump = jump;
        controls.sneak = sneak;
        controls.sprint = sprinting;
        controls.flying = Flying();
        controls.flyingAtTickStart = flyingAtTickStart;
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
        const bool javaBoatMounted =
            (modern || java1201) && riding &&
            session.Entities().FindUnique(session.Movement().RidingUid(), mount) &&
            (mount.type == "minecraft:boat" || (java1201 && mount.type == "minecraft:chest_boat"));
        const bool driveBoat = javaBoatMounted && session.Movement().RidingAsDriver() && !asleep &&
                               !session.javaWorld.CameraEntity();
        if (!driveBoat)
            javaBoatRuntime = 0;
        auto* passenger = actors.try_get<movement::Passenger>(self);
        if (passenger)
            passenger->seatKnown = javaBoatMounted;
        if (asleep || session.javaWorld.CameraEntity()) {
            state.vx = state.vy = state.vz = 0;
            sprinting = false;
            if (modern && asleep)
                physics::java1122::ResizePose(state, world, false, true, false);
        } else if (java1201 && javaBoatMounted) {
            if (driveBoat) {
                const auto gravity = mount.props.find("java_no_gravity");
                const physics::java1201::BoatControls rowing{
                    input.IsDown(Action::Left) || strafe < 0, input.IsDown(Action::Right) || strafe > 0,
                    input.IsDown(Action::Forward) || forward > 0, input.IsDown(Action::Back) || forward < 0,
                    gravity != mount.props.end() && gravity->second != 0};
                vehiclePose = TickJava1201Boat(session, world, mount, rowing);
            }

            const float turn = vehiclePose ? javaBoatMotion.turn : 0.f;
            javaYaw = physics::java1201::BoatRiderYaw(javaYaw + turn, mount.yaw);
            state.yaw = javaYaw;
            javaCameraYaw = javaYaw + 90.f;
            forcedYaw = javaCameraYaw;

            const auto offset = physics::java1201::BoatSeat(
                mount.yaw, mount.type == "minecraft:chest_boat", mount.variant == 8,
                session.javaPlayer.PassengerCount() > 1, session.javaPlayer.PassengerIndex() == 0);
            state.x = mount.pos.x + offset[0];
            state.y = mount.pos.y + offset[1];
            state.z = mount.pos.z + offset[2];
            state.vx = state.vy = state.vz = 0;
            state.hasBox = false;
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
                                                              java::Version::Release1122);
                physics::java189::BorderedWorld bounded(world, session.javaWorld.Border(), state,
                                                        entityBoxes);
                const physics::java1122::BoatControls rowing{
                    input.IsDown(Action::Left) || strafe < 0, input.IsDown(Action::Right) || strafe > 0,
                    input.IsDown(Action::Forward) || forward > 0, input.IsDown(Action::Back) || forward < 0};
                physics::java1122::TickBoat(javaBoat, rowing, bounded);
                if (session.Entities().PredictJavaVehicle(mount, {javaBoat.x, javaBoat.y, javaBoat.z},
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
        } else if (passenger) {
            state.x = passenger->seat.x;
            state.y = passenger->seat.y;
            state.z = passenger->seat.z;
            state.vx = state.vy = state.vz = 0;
            state.hasBox = false;
        } else {
            // Interpolation has just advanced for this tick. Use current Java
            // vehicle boxes, not the previous render-frame's Bedrock snapshot.
            std::vector<physics::Box> entityBoxes;
            if (!controls.noClip)
                session.Entities().SnapshotJavaCollisionBoxes(
                    session.Movement().RidingUid(), entityBoxes,
                    static_cast<java::Version>(session.ServerProtocol()));
            physics::java189::BorderedWorld bounded(world, session.javaWorld.Border(), state, entityBoxes);
            if (java1201) {
                physics::java1201::Tick(state, controls, travel, bounded);
                if (state.gliding)
                    physics::java1122::BoostAttachedRockets(state, javaPitch,
                                                            session.javaPlayer.AttachedRocketCount());

                SetGliding(state.gliding);
                movement::setFlag<movement::Swimming>(actors, self, state.swimming);
                movement::setFlag<movement::Crawling>(actors, self, state.crawling);
                sneaking = state.collisionHeight == 1.5f;
            } else if (modern) {
                const double startX = state.x, startZ = state.z;
                physics::java1122::Tick(state, controls, bounded, javaPitch, Gliding(), levitation);
                physics::java1122::BoostAttachedRockets(state, javaPitch,
                                                        session.javaPlayer.AttachedRocketCount());
                // Entity.move: distanceWalkedModified grows by 0.6 per block moved, except while
                // sneaking on the ground. The sweep attack compares one tick of it with the
                // walking speed, so 1.12.2 needs it as well as 1.20.1.
                state.javaPreviousWalkDistance = state.javaWalkDistance;
                if (!(controls.sneak && state.onGround))
                    state.javaWalkDistance +=
                        static_cast<float>(std::hypot(state.x - startX, state.z - startZ) * 0.6);
            } else
                physics::java189::Tick(state, controls, bounded);
        }
        if (Flying() && state.onGround && !session.Spectator()) {
            actors.remove<movement::Flying>(self);
            // Landing may follow a flight toggle in the same tick. Send both transitions.
            actors.emplace_or_replace<movement::FlightRequest>(self, movement::FlightRequest::Stop);
            reportFlight();
        }
        SetSprinting(sprinting);
        SetSneaking(sneaking);
        jumpHeld = jump;
        prevForwardHigh = sprintForward >= 0.8f;
        prevSneakInput = sneak;
        const double horizontal = std::hypot(state.x - previous.x, state.z - previous.z),
                     vertical = state.y - previous.y;
        walkBob.Tick(horizontal, std::hypot(state.vx, state.vz), state.onGround && !Flying(), false, vertical,
                     sneaking);
        tickTravelDistance = std::hypot(horizontal, vertical);
        travelDistance += tickTravelDistance;
        ++tickCounter;
        const int bowTicks = fovBow ? static_cast<int>(std::min<uint64_t>(
                                          tickCounter >= itemUseStart ? tickCounter - itemUseStart : 0, 20))
                                    : -1;
        fov.Tick(JavaMovementFovTarget(controls.speed, session.Player().WalkSpeed(), Flying(), bowTicks,
                                       false, fovEffectsEnabled ? 1.0f : 0.0f));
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
        if (java1201) {
            packet.javaCollisionPose = {state.collisionHeight, state.fallDistance, sneak,
                                        travel.leatherBoots};
        }
        packet.eyeHeight = EyeHeight(session);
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
        if (const auto* request = actors.try_get<movement::FlightRequest>(self))
            packet.flags.push_back(*request == movement::FlightRequest::Start ? InputFlag::StartFlying
                                                                              : InputFlag::StopFlying);
        // EntityPlayerSP keeps sending its movement packets while asleep.
        if (session.Actions().SendMove(packet))
            actors.remove<movement::FlightRequest>(self);
        if (java1201) {
            const auto moving = session.NetLevel().AdvanceJavaPistons();
            if (!controls.noClip && !riding && !moving.empty())
                physics::java1201::PushPlayer(state, world, moving);
        }

        endEntityTick();

        if (tickObserver) {
            physics::Input in;
            in.forward = forward;
            in.strafe = strafe;
            in.jump = jump;
            in.sprint = sprinting;
            in.sneak = sneaking;
            in.flying = Flying();
            tickObserver(session.Movement().LastAuthTick(), state, in);
        }
    }

}
