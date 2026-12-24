#pragma once
#include "client/systems/actor/component/shared/Fuse.hpp"
#include "client/systems/actor/component/shared/PreviousTransform.hpp"
#include "client/systems/actor/component/shared/ProjectileView.hpp"
#include "client/systems/actor/component/shared/Ticked.hpp"
#include "client/systems/actor/component/shared/Transform.hpp"
#include "util/Ecs.hpp"

namespace perlin::entity {
    using namespace ecs;

    void startTick(Query<Read<Transform>, ReadWrite<PreviousTransform>> actors,
                   Query<Read<Transform>, Without<Ticked>> fresh, Change<Ticked> ticked,
                   Query<ReadWrite<ProjectileView>> projectiles, Query<ReadWrite<Fuse>> fuses);
}
