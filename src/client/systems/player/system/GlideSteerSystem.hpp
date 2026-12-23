#pragma once
#include "client/systems/player/component/Gliding.hpp"
#include "client/systems/player/component/Instabuild.hpp"
#include "client/systems/player/component/JumpInput.hpp"
#include "util/Ecs.hpp"

namespace perlin::movement {
    using namespace ecs;

    void steerGliding(Query<ReadWrite<Gliding>, Read<JumpInput>, Maybe<Instabuild>> gliders);
}
