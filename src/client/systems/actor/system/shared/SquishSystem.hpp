#pragma once
#include "client/systems/actor/component/shared/OnGround.hpp"
#include "client/systems/actor/component/shared/Squish.hpp"
#include "client/systems/actor/component/shared/SquishView.hpp"
#include "util/Ecs.hpp"

namespace perlin::entity {
    using namespace ecs;

    void squish(Query<ReadWrite<SquishView>, ReadWrite<Squish>, Maybe<OnGround>> slimes);
}
