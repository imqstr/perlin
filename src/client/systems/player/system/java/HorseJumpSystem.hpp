#pragma once
#include "client/systems/player/component/shared/JumpInput.hpp"
#include "client/systems/player/component/java/HorseJump.hpp"
#include "client/systems/player/component/java/Vehicle.hpp"
#include "util/Ecs.hpp"

namespace perlin::movement {
    using namespace ecs;

    void chargeHorseJump(Query<ReadWrite<HorseJump>, Read<JumpInput>, Maybe<JavaVehicle>> riders,
                         Change<HorseJumpRequest> requests);
}
