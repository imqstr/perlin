#pragma once
#include "client/systems/player/component/bedrock/vehicle/AngularVelocity.hpp"
#include "client/systems/player/component/bedrock/vehicle/BoatGrip.hpp"
#include "client/systems/player/component/bedrock/vehicle/BoatPaddles.hpp"
#include "client/systems/player/component/bedrock/vehicle/Rotation.hpp"
#include "client/systems/player/component/bedrock/vehicle/Submersion.hpp"
#include "client/systems/player/component/bedrock/vehicle/Velocity.hpp"
#include "util/Ecs.hpp"

namespace perlin::movement::vehicle {
    using namespace ecs;

    void steerBoats(Query<ReadWrite<BoatPaddles>, ReadWrite<Velocity>, ReadWrite<AngularVelocity>,
                          ReadWrite<Rotation>, Read<BoatGrip>, Read<Submersion>>
                        boats);
}
