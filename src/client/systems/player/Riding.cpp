#include "client/systems/player/LocalPlayer.hpp"

#include "client/systems/blocks/BlockCollision.hpp"
#include "client/systems/actor/EntityMotion.hpp"
#include "client/systems/player/DrivenVehicle.hpp"
#include "protocol/Packets.hpp"
#include "world/movement/LidWorld.hpp"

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

        entt::entity mountBoat(entt::registry& vehicles, const entity::Entity& from) {
            const auto boat = spawn(vehicles, vehicle::DrivenBoat{});
            vehicles.get<vehicle::Position>(boat) = {static_cast<float>(from.pos.x),
                                                     static_cast<float>(from.pos.y),
                                                     static_cast<float>(from.pos.z)};
            if (from.boxWidth > 0.0f && from.boxHeight > 0.0f) {
                vehicles.get<vehicle::BoatSize>(boat) = {from.boxWidth, from.boxHeight};
            }
            setFlag<vehicle::OnGround>(vehicles, boat, from.onGround);
            return boat;
        }

        entt::entity mountHorse(entt::registry& vehicles, const entity::Entity& from) {
            const auto horse = spawn(vehicles, vehicle::DrivenHorse{});
            const bool sized = from.boxWidth > 0.0f && from.boxHeight > 0.0f;
            const float width = sized ? from.boxWidth : 1.4f;
            const float height = sized ? from.boxHeight : 1.6f;
            auto& body = vehicles.get<physics::State>(horse);
            body.bodySize = std::array<float, 2>{width, height};
            body.collisionHeight = height;
            body.x = static_cast<float>(from.pos.x);
            body.y = static_cast<float>(from.pos.y);
            body.z = static_cast<float>(from.pos.z);
            body.onGround = from.onGround;
            return horse;
        }

        vehicle::HorseTraits traitsOf(const entity::Entity& horse) {
            vehicle::HorseTraits traits;
            traits.speed = attribute(horse, "minecraft:movement").value_or(0.1f);
            traits.underwaterSpeed = attribute(horse, "minecraft:underwater_movement").value_or(0.02f);
            traits.lavaSpeed = attribute(horse, "minecraft:lava_movement").value_or(0.02f);
            if ((horse.flags & Flags::CanPowerJump) != 0) {
                traits.jumpStrength = attribute(horse, "minecraft:horse.jump_strength");
            }
            traits.hasGravity = (horse.flags & Flags::AffectedByGravity) != 0;
            traits.canClimb = (horse.flags & Flags::CanClimb) != 0;
            traits.climbsWalls = (horse.flags & Flags::Wallclimbing) != 0;
            return traits;
        }
    }

    void LocalPlayer::Sit(const glm::dvec3& seat) {
        actors.get_or_emplace<Passenger>(self).seat = seat;
    }

    void LocalPlayer::StandUp() {
        actors.remove<Passenger>(self);
    }

    void LocalPlayer::SteerVehicle(const entity::Entity* ridden, RiderInput rider) {
        const bool boat = ridden && isBoat(*ridden);
        const bool horse = ridden && isRideableHorse(*ridden);
        entt::entity driven = vehicles.view<vehicle::VehicleId>().front();
        if (driven != entt::null &&
            (!(boat || horse) || vehicles.get<vehicle::VehicleId>(driven).uniqueId != ridden->uniqueId)) {
            vehicles.clear();
            driven = entt::null;
        }
        if (!boat && !horse) {
            return;
        }
        if (driven == entt::null) {
            driven = boat ? mountBoat(vehicles, *ridden) : mountHorse(vehicles, *ridden);
            vehicles.get<vehicle::VehicleId>(driven) = {ridden->uniqueId, ridden->runtimeId};
            vehicles.get<vehicle::Rotation>(driven) = {ridden->pitch, ridden->yaw};
        }
        const auto move = physics::ProcessMoveInput(rider.forward, rider.strafe, false, false);
        rider.forward = move.forward;
        rider.strafe = move.strafe;
        vehicles.get<RiderInput>(driven) = rider;
        if (boat) {
            setFlag<vehicle::Leashed>(vehicles, driven, (ridden->flags & Flags::Leashed) != 0);
        } else {
            vehicles.get<vehicle::HorseTraits>(driven) = traitsOf(*ridden);
        }
    }

    std::optional<LocalPlayer::Driven> LocalPlayer::Vehicle() const {
        for (const auto [driven, id] : vehicles.view<const vehicle::VehicleId>().each()) {
            return Driven{id.uniqueId, id.runtimeId, vehicle::poseOf(vehicles, driven)};
        }
        return std::nullopt;
    }

    void LocalPlayer::ShowVehicle(GameSession& session) {
        if (const auto driven = Vehicle()) {
            const auto& pose = driven->pose;
            session.Entities().Drive(driven->runtimeId, pose.position, pose.pitch, pose.yaw, pose.onGround);
        }
    }

    void LocalPlayer::TickVehicle(GameSession& session, const RiderInput& rider,
                                  const physics::World& world) {
        auto* passenger = actors.try_get<Passenger>(self);
        const int64_t uniqueId = session.Movement().RidingUid();
        entity::Entity ridden;
        const bool riding = passenger && uniqueId != 0 && session.Entities().FindUnique(uniqueId, ridden);
        SteerVehicle(riding && session.Movement().RidingAsDriver() ? &ridden : nullptr, rider);

        vehicle::drive(vehicles, world);
        ShowVehicle(session);

        const auto driven = Vehicle();
        session.Movement().predictedVehicleRuntime = driven ? driven->runtimeId : 0;
        if (driven) {
            ridden.pos = driven->pose.position;
            ridden.yaw = driven->pose.yaw;
        }
        if (!passenger) {
            return;
        }
        const auto seat = riding ? session.Movement().ownSeatOffset : std::nullopt;
        passenger->seatKnown = seat.has_value();
        if (seat) {
            passenger->seat = entity::motion::BedrockPlayerSeat(ridden.pos, ridden.yaw, *seat);
        }
    }

    void LocalPlayer::ApplyVehicleCorrections(GameSession& session) {
        session::VehicleCorrection correction;
        while (session.Movement().TakeVehicleCorrection(correction)) {
            if (vehicles.view<vehicle::VehicleId>().empty()) {
                continue;
            }
            const LevelCollision world(session.NetLevel(), blocksPtr);
            const physics::LidWorld lidded(world, session.NetLevel().ShulkerLids());
            if (vehicle::correct(vehicles, correction, lidded)) {
                const Driven driven = *Vehicle();
                session.Entities().Move(driven.runtimeId, driven.pose.position, driven.pose.pitch,
                                        driven.pose.yaw, driven.pose.yaw, driven.pose.onGround);
            }
        }
    }
}
