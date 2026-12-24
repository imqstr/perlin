#pragma once
#include "client/systems/multiplayer/session/VehicleCorrection.hpp"
#include "client/systems/player/component/bedrock/vehicle/RiderInput.hpp"
#include "client/systems/player/component/bedrock/ClimbAbility.hpp"
#include "client/systems/player/component/bedrock/Simulated.hpp"
#include "client/systems/player/component/bedrock/TravelIntent.hpp"
#include "client/systems/player/component/bedrock/vehicle/VehicleHistory.hpp"
#include "client/systems/player/component/bedrock/vehicle/Boat.hpp"
#include "client/systems/player/component/bedrock/vehicle/BoatGrip.hpp"
#include "client/systems/player/component/bedrock/vehicle/BoatSize.hpp"
#include "client/systems/player/component/bedrock/vehicle/Horse.hpp"
#include "client/systems/player/component/bedrock/vehicle/VehicleId.hpp"

#include <cstdint>
#include <entt/entity/registry.hpp>

namespace perlin::physics {
    class World;
}

// The vehicle that the player drives, alone in its own registry: a replay must move nothing else.
namespace perlin::movement::vehicle {
    // Everything a driven vehicle always has. Other components come and go.
    using DrivenBoat = entt::type_list<Boat, VehicleId, RiderInput, Position, Velocity, Rotation,
                                       AngularVelocity, BoatSize, BoatGrip, BoatPaddles, Submersion,
                                       WaveClock, physics::bds::RecoveryState, TickHistory<BoatTick>>;
    using DrivenHorse =
        entt::type_list<Horse, VehicleId, Simulated, RiderInput, HorseTraits, physics::State,
                        physics::bds::RecoveryState, physics::Attributes, ClimbAbility, TravelIntent,
                        Rotation, JumpCharge, WaveClock, TickHistory<HorseTick>>;

    void drive(entt::registry& vehicles, const physics::World& world);
    // Gives the last tick the number it was sent with.
    void stamp(entt::registry& vehicles, uint64_t tick);
    // Returns whether the server disagreed and the vehicle moved.
    bool correct(entt::registry& vehicles, const session::VehicleCorrection& server,
                 const physics::World& world);
}
