#pragma once
#include "client/systems/model/component/OnGround.hpp"
#include "client/systems/model/component/Squish.hpp"
#include "client/systems/model/component/SquishView.hpp"
#include "util/Ecs.hpp"

namespace perlin::entity {
    using namespace ecs;

    void squish(Query<ReadWrite<SquishView>, ReadWrite<Squish>, Maybe<OnGround>> slimes);
}
