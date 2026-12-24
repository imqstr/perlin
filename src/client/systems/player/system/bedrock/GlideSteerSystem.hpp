#pragma once
#include "client/systems/player/component/shared/Gliding.hpp"
#include "client/systems/player/component/bedrock/Instabuild.hpp"
#include "client/systems/player/component/shared/JumpInput.hpp"
#include "util/Ecs.hpp"

namespace perlin::movement {
    using namespace ecs;

    void steerGliding(Query<ReadWrite<Gliding>, Read<JumpInput>, Maybe<Instabuild>> gliders);
}
