#pragma once
#include "client/systems/player/component/bedrock/AngularVelocity.hpp"
#include "client/systems/player/component/bedrock/BoatGrip.hpp"
#include "client/systems/player/component/bedrock/BoatPaddles.hpp"
#include "client/systems/player/component/bedrock/Rotation.hpp"
#include "client/systems/player/component/bedrock/Submersion.hpp"
#include "client/systems/player/component/bedrock/Velocity.hpp"
#include "util/Ecs.hpp"

namespace perlin::movement::vehicle {
    using namespace ecs;

    void steerBoats(Query<ReadWrite<BoatPaddles>, ReadWrite<Velocity>, ReadWrite<AngularVelocity>,
                          ReadWrite<Rotation>, Read<BoatGrip>, Read<Submersion>>
                        boats);
}
