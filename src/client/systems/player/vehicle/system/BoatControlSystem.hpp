#pragma once
#include "client/systems/player/vehicle/component/AngularVelocity.hpp"
#include "client/systems/player/vehicle/component/BoatGrip.hpp"
#include "client/systems/player/vehicle/component/BoatPaddles.hpp"
#include "client/systems/player/vehicle/component/Rotation.hpp"
#include "client/systems/player/vehicle/component/Submersion.hpp"
#include "client/systems/player/vehicle/component/Velocity.hpp"
#include "util/Ecs.hpp"

namespace perlin::movement::vehicle {
    using namespace ecs;

    void steerBoats(Query<ReadWrite<BoatPaddles>, ReadWrite<Velocity>, ReadWrite<AngularVelocity>,
                          ReadWrite<Rotation>, Read<BoatGrip>, Read<Submersion>>
                        boats);
}
