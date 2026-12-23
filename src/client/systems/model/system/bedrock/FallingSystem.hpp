#pragma once
#include "client/systems/model/component/shared/BlockCollision.hpp"
#include "client/systems/model/component/shared/Collected.hpp"
#include "client/systems/model/component/shared/CollisionBox.hpp"
#include "client/systems/model/component/shared/Falling.hpp"
#include "client/systems/model/component/shared/MoveSerial.hpp"
#include "client/systems/model/component/shared/OnGround.hpp"
#include "client/systems/model/component/shared/PreviousTransform.hpp"
#include "client/systems/model/component/shared/Transform.hpp"
#include "client/systems/model/component/shared/Velocity.hpp"
#include "util/Ecs.hpp"

namespace perlin::entity {
    using namespace ecs;

    void fallBedrock(Query<ReadWrite<Transform>, ReadWrite<PreviousTransform>, ReadWrite<Velocity>,
                           ReadWrite<MoveSerial>, ReadWrite<Falling>, Without<Collected>, Maybe<CollisionBox>>
                         actors,
                     Change<OnGround> ground, Shared<BlockCollision> blocks);
}
