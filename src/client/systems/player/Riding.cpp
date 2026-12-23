#include "client/systems/player/LocalPlayer.hpp"

#include "client/systems/blocks/BlockCollision.hpp"
#include "client/systems/model/EntityMotion.hpp"
#include "client/systems/player/component/RidingBoat.hpp"
#include "client/systems/player/component/RidingHorse.hpp"
#include "client/systems/player/component/Terrain.hpp"
#include "client/systems/player/component/VehicleMoved.hpp"
#include "client/systems/player/system/VehicleTick.hpp"
#include "protocol/Packets.hpp"

namespace perlin {
    using namespace movement;
    namespace Flags = proto::FlagsMetadataFlags1;

    namespace {
        bool isBoat(const entity::Entity& vehicle) {
            return vehicle.type.contains("boat");
        }

        bool isRideableHorse(const entity::Entity& vehicle) {
            const std::string& type = vehicle.type;
            const bool horse = type == "minecraft:horse" || type == "minecraft:donkey" ||
                               type == "minecraft:mule" || type == "minecraft:skeleton_horse" ||
                               type == "minecraft:zombie_horse";
            return horse && (vehicle.flags & Flags::Tamed) != 0 && (vehicle.flags & Flags::Saddled) != 0;
        }

        std::optional<float> attribute(const entity::Entity& vehicle, const char* name) {
            const auto found = vehicle.attributes.find(name);
            return found == vehicle.attributes.end() ? std::nullopt : std::optional(found->second.value);
        }

        physics::vehicle::Boat boatFrom(const entity::Entity& vehicle) {
            physics::vehicle::Boat boat;
            boat.x = static_cast<float>(vehicle.pos.x);
            boat.y = static_cast<float>(vehicle.pos.y);
            boat.z = static_cast<float>(vehicle.pos.z);
            boat.pitch = vehicle.pitch;
            boat.yaw = vehicle.yaw;
            if (vehicle.boxWidth > 0.0f && vehicle.boxHeight > 0.0f) {
                boat.width = vehicle.boxWidth;
                boat.height = vehicle.boxHeight;
            }
            boat.onGround = vehicle.onGround;
            return boat;
        }

        physics::vehicle::Horse horseFrom(const entity::Entity& vehicle) {
            physics::vehicle::Horse horse;
            const bool sized = vehicle.boxWidth > 0.0f && vehicle.boxHeight > 0.0f;
            const float width = sized ? vehicle.boxWidth : 1.4f;
            const float height = sized ? vehicle.boxHeight : 1.6f;
            horse.state.mobSize = std::array<float, 2>{width, height};
            horse.state.collisionHeight = height;
            horse.state.x = static_cast<float>(vehicle.pos.x);
            horse.state.y = static_cast<float>(vehicle.pos.y);
            horse.state.z = static_cast<float>(vehicle.pos.z);
            horse.state.onGround = vehicle.onGround;
            horse.state.yaw = vehicle.yaw;
            horse.pitch = horse.previousPitch = vehicle.pitch;
            horse.yaw = horse.previousYaw = vehicle.yaw;
            return horse;
        }

        physics::vehicle::HorseInput horseSteering(const entity::Entity& vehicle,
                                                   const physics::MoveVector& move, const RiderInput& rider) {
            physics::vehicle::HorseInput in;
            in.forward = move.forward;
            in.strafe = move.strafe;
            in.riderYaw = rider.yaw;
            in.riderPitch = rider.pitch;
            in.jumpHeld = rider.jump;
            in.movement = attribute(vehicle, "minecraft:movement").value_or(0.1f);
            in.jumpStrength = attribute(vehicle, "minecraft:horse.jump_strength");
            in.underwaterMovement = attribute(vehicle, "minecraft:underwater_movement").value_or(0.02f);
            in.lavaMovement = attribute(vehicle, "minecraft:lava_movement").value_or(0.02f);
            in.canPowerJump = (vehicle.flags & Flags::CanPowerJump) != 0;
            in.hasGravity = (vehicle.flags & Flags::AffectedByGravity) != 0;
            in.canClimb = (vehicle.flags & Flags::CanClimb) != 0;
            in.wallClimbing = (vehicle.flags & Flags::Wallclimbing) != 0;
            return in;
        }

        // The component of the vehicle being driven. Another vehicle starts a new one.
        template <class Riding, class Mount>
        Riding& mounted(entt::registry& actors, entt::entity self, const entity::Entity& vehicle,
                        Mount mount) {
            if (auto* riding = actors.try_get<Riding>(self); riding && riding->uniqueId == vehicle.uniqueId) {
                return *riding;
            }
            return actors.emplace_or_replace<Riding>(self, Riding{.uniqueId = vehicle.uniqueId,
                                                                  .runtimeId = vehicle.runtimeId,
                                                                  .vehicle = mount(vehicle)});
        }
    }

    void LocalPlayer::Sit(const glm::dvec3& seat) {
        actors.get_or_emplace<Passenger>(self).seat = seat;
    }

    void LocalPlayer::StandUp() {
        actors.remove<Passenger>(self);
    }

    void LocalPlayer::SteerVehicle(const entity::Entity* vehicle, const RiderInput& rider) {
        const auto move = physics::ProcessMoveInput(rider.forward, rider.strafe, false, false);
        if (vehicle && isBoat(*vehicle)) {
            mounted<RidingBoat>(actors, self, *vehicle, boatFrom).steering = {
                .moveX = -move.strafe,
                .moveZ = move.forward,
                .controlled = true,
                .leashed = (vehicle->flags & Flags::Leashed) != 0,
            };
        } else {
            actors.remove<RidingBoat>(self);
        }
        if (vehicle && isRideableHorse(*vehicle)) {
            mounted<RidingHorse>(actors, self, *vehicle, horseFrom).steering =
                horseSteering(*vehicle, move, rider);
        } else {
            actors.remove<RidingHorse>(self);
        }
    }

    std::optional<LocalPlayer::Driven> LocalPlayer::Vehicle() const {
        const auto describe = [](const auto& driven) {
            return Driven{driven.uniqueId, driven.runtimeId, poseOf(driven.vehicle)};
        };
        if (const auto* boat = actors.try_get<RidingBoat>(self)) {
            return describe(*boat);
        }
        if (const auto* horse = actors.try_get<RidingHorse>(self)) {
            return describe(*horse);
        }
        return std::nullopt;
    }

    void LocalPlayer::ShowVehicle(GameSession& session) {
        if (actors.remove<VehicleMoved>(self) == 0) {
            return;
        }
        const auto [uniqueId, runtimeId, pose] = *Vehicle();
        session.Entities().Move(runtimeId, pose.position, pose.pitch, pose.yaw, pose.yaw, pose.onGround);
    }

    void LocalPlayer::TickVehicle(GameSession& session, const RiderInput& rider,
                                  const physics::World& world) {
        auto* passenger = actors.try_get<Passenger>(self);
        const int64_t uniqueId = session.Movement().RidingUid();
        entity::Entity vehicle;
        const bool riding = passenger && uniqueId != 0 && session.Entities().FindUnique(uniqueId, vehicle);
        SteerVehicle(riding && session.Movement().RidingAsDriver() ? &vehicle : nullptr, rider);

        actors.ctx().insert_or_assign(Terrain{&world});
        ecs::run(vehicleTick, actors);
        ShowVehicle(session);

        const auto driven = Vehicle();
        session.SetPredictedVehicle(driven ? driven->runtimeId : 0);
        if (driven) {
            vehicle.pos = driven->pose.position;
            vehicle.yaw = driven->pose.yaw;
        }
        if (!passenger) {
            return;
        }
        const auto seat = riding ? session.OwnSeatOffset() : std::nullopt;
        passenger->seatKnown = seat.has_value();
        if (seat) {
            passenger->seat = entity::motion::BedrockPlayerSeat(vehicle.pos, vehicle.yaw, *seat);
        }
    }

    void LocalPlayer::StampVehicleTick(uint64_t tick) {
        if (auto* boat = actors.try_get<RidingBoat>(self)) {
            boat->history.ticks.back().tick = tick;
        }
        if (auto* horse = actors.try_get<RidingHorse>(self)) {
            horse->history.ticks.back().tick = tick;
        }
    }

    void LocalPlayer::ApplyVehicleCorrections(GameSession& session) {
        session::VehicleCorrection correction;
        while (session.TakeVehicleCorrection(correction)) {
            if (!actors.any_of<RidingBoat, RidingHorse>(self)) {
                continue;
            }
            const LevelCollision world(session.NetLevel(), blocksPtr);
            actors.ctx().insert_or_assign(Terrain{&world});
            actors.ctx().insert_or_assign(correction);
            ecs::run(vehicleCorrection, actors);
            ShowVehicle(session);
        }
    }
}
