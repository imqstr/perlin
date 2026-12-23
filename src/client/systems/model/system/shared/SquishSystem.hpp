#pragma once
#include "client/systems/model/component/shared/OnGround.hpp"
#include "client/systems/model/component/shared/Squish.hpp"
#include "client/systems/model/component/shared/SquishView.hpp"
#include "util/Ecs.hpp"

namespace perlin::entity {
    using namespace ecs;

    void squish(Query<ReadWrite<SquishView>, ReadWrite<Squish>, Maybe<OnGround>> slimes);
}
