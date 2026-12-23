#pragma once
#include "client/systems/player/component/HorseJump.hpp"
#include "client/systems/player/component/JavaVehicle.hpp"
#include "client/systems/player/component/JumpInput.hpp"
#include "util/Ecs.hpp"

namespace perlin::movement {
    using namespace ecs;

    void chargeHorseJump(Query<ReadWrite<HorseJump>, Read<JumpInput>, Maybe<JavaVehicle>> riders,
                         Change<HorseJumpRequest> requests);
}
