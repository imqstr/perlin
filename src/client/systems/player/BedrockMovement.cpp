#include "client/systems/mods/PresentationOverrides.hpp"
#include "client/systems/player/MovementState.hpp"
#include "client/systems/player/LocalPlayer.hpp"
#include "client/systems/player/component/ArmorFlyEnabled.hpp"
#include "client/systems/player/component/Blind.hpp"
#include "client/systems/player/component/CrawlRequest.hpp"
#include "client/systems/player/component/FlightRequest.hpp"
#include "client/systems/player/component/FlightToggleEnabled.hpp"
#include "client/systems/player/component/FreezeImmune.hpp"
#include "client/systems/player/component/GlideRequest.hpp"
#include "client/systems/player/component/Hungry.hpp"
#include "client/systems/player/component/Instabuild.hpp"
#include "client/systems/player/component/ItemUseSlowdown.hpp"
#include "client/systems/player/component/JumpStarted.hpp"
#include "client/systems/player/component/Passenger.hpp"
#include "client/systems/player/component/Simulated.hpp"
#include "client/systems/player/component/SneakRequest.hpp"
#include "client/systems/player/component/SprintRequest.hpp"
#include "client/systems/player/component/SwimRequest.hpp"
#include "client/systems/player/component/Teleported.hpp"
#include "client/systems/player/component/Terrain.hpp"
#include "client/systems/player/component/TouchInput.hpp"
#include "client/systems/player/system/MovementStateTick.hpp"
#include "world/item/Items.hpp"

#include "protocol/Packets.hpp"
#include "network/bedrock/PlayerConstants.hpp"
#include "util/Env.hpp"

#include <algorithm>
#include <cmath>
#include <string_view>
#include <utility>
#include "util/Log.hpp"

namespace perlin {
    using namespace player_movement;
    namespace {
        float BedrockYaw(float cameraYaw) {
            float yaw = std::fmod(cameraYaw - 90.0f, 360.0f);
            if (yaw >= 180.0f)
                yaw -= 360.0f;
            if (yaw < -180.0f)
                yaw += 360.0f;
            return yaw;
        }

        bool EnablesFlight(const GameSession::ItemStackInfo& chest) {
            const auto& item = items::find(chest.name);
            return !chest.Empty() && item.glides && chest.damage < item.maxDurability - 1;
        }

        bool PlaysAs(GameSession& session, int gameMode) {
            return session.GameType() == gameMode ||
                   (session.GameType() == 5 && session.World().Settings().worldGameMode == gameMode);
        }

        std::string_view ItemName(const GameSession::ItemStackInfo& item) {
            std::string_view name = item.Empty() ? std::string_view{} : item.name;
            if (name.starts_with("minecraft:"))
                name.remove_prefix(10);
            return name;
        }

        bool WearsLeather(GameSession& session) {
            for (const auto& piece : session.GetArmor()) {
                const std::string_view name = ItemName(piece);
                if (name == "leather_helmet" || name == "leather_chestplate" || name == "leather_leggings" ||
                    name == "leather_boots")
                    return true;
            }
            return false;
        }

        // What the server decides about the next step. The systems add what the player does.
        physics::Input ServerInput(GameSession& session, bool flying) {
            const auto flags = session.Player().ActorFlags();
            physics::Input in;
            in.immobile = session.Player().IsImmobile();
            in.flying = flying;
            in.creativeFlight = PlaysAs(session, 1);
            in.canClimb = (flags[0] & proto::FlagsMetadataFlags1::CanClimb) != 0;
            in.wallClimbing = (flags[0] & proto::FlagsMetadataFlags1::Wallclimbing) != 0;
            in.actorMovementFlags = static_cast<uint8_t>(flags[0]);
            in.pushTowardsClosestSpace =
                (flags[1] & proto::FlagsMetadataFlags2::PushTowardsClosestSpace) != 0;
            in.gravity.hasGravity = (flags[0] & proto::FlagsMetadataFlags1::AffectedByGravity) != 0;
            in.canStandOnPowderSnow = ItemName(session.GetArmorItem(3)) == "leather_boots";
            return in;
        }

        physics::Attributes ServerAttributes(GameSession& session,
                                             const std::vector<GameSession::EffectState>& effects) {
            physics::Attributes attributes;
            attributes.flySpeed = session.Player().FlySpeed();
            attributes.verticalFlySpeed = session.Player().VFlySpeed();
            attributes.airDrag = session.Player().AirDragAttribute();
            attributes.waterWalkSpeedEnchant = session.WaterWalkSpeedEnchant();
            attributes.soulSpeed = session.SoulSpeedEnchant() > 0;
            attributes.underwaterSpeed = session.Player().UnderwaterMovementSpeedAttribute();
            attributes.lavaSpeed = session.Player().LavaMovementSpeedAttribute();
            for (const auto& effect : effects) {
                if (effect.id == 8)
                    attributes.jumpBoost = effect.amplifier + 1;
                else if (effect.id == 24)
                    attributes.levitation = effect.amplifier + 1;
                else if (effect.id == 27)
                    attributes.slowFalling = true;
                else if (effect.id == 33)
                    attributes.weaving = true;
            }
            return attributes;
        }

        // What the player did this tick, in the order the server has always received it.
        class MoveReport {
        public:
            MoveReport(const entt::registry& actors, entt::entity self) : actors(actors), self(self) {}

            std::vector<uint32_t> Flags() {
                const auto& stick = actors.get<movement::StickInput>(self);
                const bool left = stick.strafe < 0.0f, right = stick.strafe > 0.0f;
                const bool forward = stick.forward > 0.0f, back = stick.forward < 0.0f;
                Add(forward, {InputFlag::Up});
                Add(back, {InputFlag::Down});
                Add(left, {InputFlag::Left});
                Add(right, {InputFlag::Right});
                Add(forward && left, {Flag::UpLeft});
                Add(forward && right, {Flag::UpRight});
                Add(back && left, {Flag::DownLeft});
                Add(back && right, {Flag::DownRight});

                const auto& jump = actors.get<movement::JumpInput>(self);
                Add(jump.held, {Flag::JumpDown, Flag::Jumping, Flag::JumpCurrentRaw, Flag::WantUp});
                Add(Is<movement::JumpStarted>(), {Flag::StartJumping});
                Add(jump.pressed, {Flag::JumpPressedRaw});
                Add(jump.released, {Flag::JumpReleasedRaw});

                const auto& sneak = actors.get<movement::SneakInput>(self);
                Add(sneak.held, {Flag::Sneaking, Flag::SneakDown, Flag::SneakCurrentRaw, Flag::WantDown});
                AddRequest<movement::SneakRequest>(Flag::StartSneaking, Flag::StopSneaking);
                Add(sneak.pressed, {Flag::SneakPressedRaw});
                Add(sneak.released, {Flag::SneakReleasedRaw});

                Add(actors.get<movement::SprintInput>(self).held, {Flag::SprintDown});
                Add(Is<movement::Sprinting>(), {Flag::Sprinting});
                AddRequest<movement::SprintRequest>(Flag::StartSprinting, Flag::StopSprinting);
                AddRequest<movement::SwimRequest>(Flag::StartSwimming, Flag::StopSwimming);
                AddRequest<movement::CrawlRequest>(Flag::StartCrawling, Flag::StopCrawling);
                AddRequest<movement::GlideRequest>(Flag::StartGliding, Flag::StopGliding);

                const auto& state = actors.get<physics::State>(self);
                const bool startsSpin = actors.get<physics::Input>(self).riptideLevel > 0;
                const bool spun = startsSpin || actors.get<movement::PreviousState>(self).state.spinAttack;
                Add(startsSpin, {Flag::StartSpinAttack});
                Add(spun && !state.spinAttack, {Flag::StopSpinAttack});

                Add(Is<movement::Flying>() && jump.held, {Flag::Ascend});
                Add(Is<movement::Flying>() && sneak.held, {Flag::Descend});
                AddRequest<movement::FlightRequest>(InputFlag::StartFlying, InputFlag::StopFlying);
                Add(state.horizontalCollision, {Flag::HorizontalCollision});
                Add(state.verticalCollision, {Flag::VerticalCollision});
                return std::move(flags);
            }

        private:
            template <class T> bool Is() const {
                return actors.all_of<T>(self);
            }
            void Add(bool on, std::initializer_list<uint32_t> added) {
                if (on)
                    flags.insert(flags.end(), added);
            }
            template <class Request> void AddRequest(uint32_t start, uint32_t stop) {
                if (const auto* request = actors.try_get<Request>(self))
                    flags.push_back(*request == Request::Start ? start : stop);
            }

            const entt::registry& actors;
            entt::entity self;
            std::vector<uint32_t> flags;
        };
    }

    // The player's keys, stick and camera become components.
    void LocalPlayer::ReadInput(const GameSession& session, const InputManager& input, const Camera& camera) {
        const bool asleep = session.Player().Sleeping();
        actors.emplace_or_replace<movement::StickInput>(
            self, asleep ? 0.0f : input.Axis(Action::Forward, Action::Back),
            asleep ? 0.0f : input.Axis(Action::Right, Action::Left));
        actors.get<movement::JumpInput>(self).update(!asleep && input.IsDown(Action::Jump));
        actors.get<movement::SneakInput>(self).update(sneakToggle ? sneakLatch : input.IsDown(Action::Sneak));
        actors.get<movement::SprintInput>(self).update(
            sprintToggle ? sprintLatch || input.InjectedDown(Action::Sprint) : input.IsDown(Action::Sprint));
        movement::setFlag<movement::TouchInput>(actors, self, input.Device() == InputDevice::Touch);
        actors.emplace_or_replace<movement::Look>(self, camera.yaw, camera.pitch);
        if (itemSlow && input.IsDown(Action::Use) && (!itemSlowUntil || tickCounter < itemSlowUntil))
            actors.emplace_or_replace<movement::ItemUseSlowdown>(self, itemSlowModifier);
        else
            actors.remove<movement::ItemUseSlowdown>(self);
    }

    // What the server says about the player becomes components.
    void LocalPlayer::ReadSession(GameSession& session,
                                  const std::vector<GameSession::EffectState>& effects) {
        const auto& abilities = session.Player();
        const auto vitals = session.GetVitals();
        movement::setFlag<movement::Hungry>(actors, self,
                                            vitals.known && vitals.hunger <= 6.0f && !abilities.MayFly());
        movement::setFlag<movement::Blind>(actors, self,
                                           std::ranges::contains(effects, 15, &GameSession::EffectState::id));
        movement::setFlag<movement::ArmorFlyEnabled>(actors, self, EnablesFlight(session.GetArmorItem(1)));
        movement::setFlag<movement::FlightToggleEnabled>(
            actors, self, abilities.MayFly() && !session.Spectator() && !rideLock);
        movement::setFlag<movement::Instabuild>(actors, self, abilities.Instabuild());
        movement::setFlag<movement::Passenger>(actors, self, rideLock);
        movement::setFlag<movement::FreezeImmune>(actors, self, WearsLeather(session) || PlaysAs(session, 6));
        actors.get<movement::SneakSpeed>(self).swiftSneak = session.SwiftSneakEnchant();
        actors.emplace_or_replace<physics::Input>(self, ServerInput(session, Flying()));
        actors.emplace_or_replace<physics::Attributes>(self, ServerAttributes(session, effects));
    }

    void LocalPlayer::Tick(GameSession& session, const InputManager& input, const Camera& cameraIn,
                           const physics::World& world, const BeforeTick& beforeTick) {
        if (session.gameEdition() == SessionEdition::Java) {
            TickJava(session, input, cameraIn, world, beforeTick);
            return;
        }
        session.TickItemCooldowns();
        const bool asleep = session.Player().Sleeping();
        const int dimension = session.World().DimensionId();
        const bool dimensionChanged = replayDimension && *replayDimension != dimension;
        replayDimension = dimension;
        const bool dimensionChanging = session.World().DimensionChanging();
        const bool savePrediction = !asleep && !rideLock && !dimensionChanged && !dimensionChanging;
        if (!savePrediction)
            history.clear();
        ApplyAttributeUpdates(session);
        Camera camera = cameraIn;
        forcedYaw.reset();
        forcedPitch.reset();
        if (std::exchange(resetControlPitch, false)) {
            camera.pitch = 0.0f;
            forcedPitch = camera.pitch;
        }
        const uint64_t nextTick = session.Movement().LastAuthTick() + 1;
        std::optional<GameSession::ServerMotion> tickTeleport;
        for (auto it = futureTeleports.begin(); it != futureTeleports.end();) {
            if (it->tick < nextTick) {
                tickTeleport = *it;
                it = futureTeleports.erase(it);
            } else {
                ++it;
            }
        }
        ApplyTeleport(state, tickTeleport);
        if (tickTeleport) {
            ++teleportSerial;
            tickTravelDistance = 0.0;
        }
        if (beforeTick)
            beforeTick();
        previous = state;
        const auto effects = session.GetEffects();
        const bool simulate = session.ColumnSettled(static_cast<int>(std::floor(state.x)) >> 4,
                                                    static_cast<int>(std::floor(state.z)) >> 4) &&
                              !asleep && !dimensionChanging;
        ReadInput(session, input, camera);
        ReadSession(session, effects);
        actors.emplace_or_replace<movement::InputTick>(self, nextTick);
        movement::setFlag<movement::Simulated>(actors, self, simulate);
        movement::setFlag<movement::Teleported>(actors, self, tickTeleport.has_value());
        if (rideLock && actors.get<movement::SneakInput>(self).pressed &&
            !(session.Player().InputLocks() & 256u))
            session.Actions().SendLeaveVehicle();

        actors.ctx().insert_or_assign(movement::Terrain{&world});
        ecs::run(systems->sense, actors);
        ecs::run(systems->tick, actors);
        ecs::run(systems->prepare, actors);

        const auto& look = actors.get<movement::Look>(self);
        if (look.yaw != camera.yaw)
            forcedYaw = look.yaw;
        if (look.pitch != camera.pitch)
            forcedPitch = look.pitch;
        state.yaw = BedrockYaw(look.yaw);

        auto& in = actors.get<physics::Input>(self);
        auto& attributes = actors.get<physics::Attributes>(self);
        Record rec;
        attributes.speed =
            session.PredictedMovementSpeed(Sprinting(), freezeStrength, rec.movementAttribute, effects);
        if (simulate) {
            in.movementEffects.insert(in.movementEffects.end(), futureMovementEffects.begin(),
                                      futureMovementEffects.end());
            futureMovementEffects.clear();
        }
        mods::PresentationOverrides::Get().ApplyMovement(in, attributes);
        rec.input = in;
        rec.attributes = attributes;
        rec.attributePresence = session.Player().MovementAttributePresence();
        const size_t recordedAttributeCount = futureAttributeUpdates.size();
        rec.attributeUpdates = futureAttributeUpdates;
        rec.effects = effects;
        const size_t recordedEffectCount = futureEffectUpdates.size();
        for (const auto& update : futureEffectUpdates)
            rec.effectUpdates.push_back(AgeEffectUpdate(update, nextTick - 1));
        rec.yaw = state.yaw;
        rec.before = state;
        rec.simulated = simulate;
        rec.freeze = freezeStrength;
        rec.teleport = tickTeleport;

        for (const auto& pending : futureMotion) {
            rec.motion = pending.velocity;
            if (PERLIN_ENV("PERLIN_BLOCK_DEBUG"))
                Log("move", "motion_apply stamp={} target={}", pending.tick, nextTick);
        }
        futureMotion.clear();
        ApplyMotion(state, rec.motion);

        const auto& stick = actors.get<movement::StickInput>(self);
        const bool drivingVehicle = TickVehicle(session, stick.forward, stick.strafe,
                                                actors.get<movement::JumpInput>(self).held, in.pitch, world);
        if (auto* passenger = actors.try_get<movement::Passenger>(self))
            passenger->seat = {rideX, rideY, rideZ};
        ecs::run(systems->travel, actors);

        rec.freezeRising = actors.get<movement::Freezing>(self).rising;
        if (actors.all_of<movement::JumpStarted>(self))
            ++jumpSerial;
        const double horizontalTravel = std::hypot(state.x - previous.x, state.z - previous.z);
        const double verticalTravel = state.y - previous.y;
        const double horizontalVelocity = attributes.speed > 0.0f ? std::hypot(state.vx, state.vz) : 0.0;
        walkBob.Tick(horizontalTravel, horizontalVelocity, state.onGround && !Flying(),
                     state.inWater && Sprinting(), verticalTravel, Sneaking());
        // Measure the simulated step, excluding teleports and prediction corrections.
        tickTravelDistance = std::hypot(horizontalTravel, verticalTravel);
        travelDistance += tickTravelDistance;
        ++tickCounter;

        const int bowTicks = fovBow ? static_cast<int>(std::min<uint64_t>(
                                          tickCounter >= itemUseStart ? tickCounter - itemUseStart : 0, 20))
                                    : -1;
        fov.Tick(JavaMovementFovTarget(attributes.speed, session.Player().WalkSpeed(), Flying(), bowTicks,
                                       fovScope && cameraIn.mode == PerspectiveMode::FirstPerson,
                                       fovEffectsEnabled ? 1.0f : 0.0f));

        GameSession::MoveInput packet;
        packet.flags = MoveReport(actors, self).Flags();
        actors.remove<movement::FlightRequest>(self);

        const auto& move = actors.get<physics::MoveVector>(self);
        packet.moveX = -move.strafe;
        packet.moveZ = move.forward;
        packet.rawX = asleep ? 0.0f : -input.AxisBeforeServerLocks(Action::Right, Action::Left);
        packet.rawZ = asleep ? 0.0f : input.AxisBeforeServerLocks(Action::Forward, Action::Back);
        const MoveAxes analog = asleep ? MoveAxes{} : input.AnalogMovement();
        packet.analogX = -analog.strafe;
        packet.analogZ = analog.forward;
        packet.device = input.Device();
        packet.interaction = input.Interaction();
        packet.yaw = BedrockYaw(look.yaw);
        packet.pitch = BedrockPitch(look.pitch);
        packet.cameraOrientation = cameraView;
        packet.eyeHeight = kPlayerEyeHeight;
        packet.position[0] = static_cast<float>(state.x);
        packet.position[1] = static_cast<float>(state.y);
        packet.position[2] = static_cast<float>(state.z);
        packet.delta[0] = static_cast<float>(state.vx);
        packet.delta[1] = static_cast<float>(state.vy);
        packet.delta[2] = static_cast<float>(state.vz);
        packet.hasDelta = true;
        packet.onGround = state.onGround;

        session.SetPose(packet.position[0], packet.position[1], packet.position[2], packet.yaw, packet.pitch);
        if (drivingVehicle && boatActive) {

            packet.eyeHeight = 0.0f;
            packet.position[0] = boat.x;
            packet.position[1] = boat.y;
            packet.position[2] = boat.z;
            packet.delta[0] = boat.vx;
            packet.delta[1] = boat.vy;
            packet.delta[2] = boat.vz;
            packet.vehicleRotation = std::array<float, 2>{boat.pitch, boat.yaw};
            packet.predictedVehicle = boatUid;
        } else if (drivingVehicle && horseActive) {
            const auto& h = horse.state;
            packet.eyeHeight = 0.0f;
            packet.position[0] = static_cast<float>(h.x);
            packet.position[1] = static_cast<float>(h.y);
            packet.position[2] = static_cast<float>(h.z);
            packet.delta[0] = static_cast<float>(h.vx);
            packet.delta[1] = static_cast<float>(h.vy);
            packet.delta[2] = static_cast<float>(h.vz);
            packet.vehicleRotation = std::array<float, 2>{horse.pitch, horse.yaw};
            packet.predictedVehicle = horseUid;
        }
        if (session.Actions().SendMove(packet)) {
            futureAttributeUpdates.erase(futureAttributeUpdates.begin(),
                                         futureAttributeUpdates.begin() +
                                             std::min(recordedAttributeCount, futureAttributeUpdates.size()));
            futureEffectUpdates.erase(futureEffectUpdates.begin(),
                                      futureEffectUpdates.begin() +
                                          std::min(recordedEffectCount, futureEffectUpdates.size()));
            if (drivingVehicle && boatActive && !boatHistory.empty())
                boatHistory.back().tick = session.Movement().LastAuthTick();
            if (drivingVehicle && horseActive && !horseHistory.empty())
                horseHistory.back().tick = session.Movement().LastAuthTick();
            rec.tick = session.Movement().LastAuthTick();
            rec.after = state;
            if (tickObserver)
                tickObserver(rec.tick, state, rec.input);
            if (savePrediction)
                history.push_back(rec);
            while (history.size() > 200)
                history.pop_front();
        }
    }

}
