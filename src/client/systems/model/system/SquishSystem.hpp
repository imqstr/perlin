#pragma once
#include "client/systems/model/EntityTracker.hpp"
#include "client/systems/model/component/OnGround.hpp"
#include "client/systems/model/component/Squish.hpp"
#include "util/Ecs.hpp"

namespace perlin::entity {
    using namespace ecs;

    void squish(Query<ReadWrite<Actor>, ReadWrite<Squish>, Maybe<OnGround>> slimes);
}
