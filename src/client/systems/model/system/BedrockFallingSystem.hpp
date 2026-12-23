#pragma once
#include "client/systems/model/component/BlockCollision.hpp"
#include "client/systems/model/component/Collected.hpp"
#include "client/systems/model/component/CollisionBox.hpp"
#include "client/systems/model/component/Falling.hpp"
#include "client/systems/model/component/MoveSerial.hpp"
#include "client/systems/model/component/OnGround.hpp"
#include "client/systems/model/component/PreviousTransform.hpp"
#include "client/systems/model/component/Transform.hpp"
#include "client/systems/model/component/Velocity.hpp"
#include "util/Ecs.hpp"

namespace perlin::entity {
    using namespace ecs;

    void fallBedrock(Query<ReadWrite<Transform>, ReadWrite<PreviousTransform>, ReadWrite<Velocity>,
                           ReadWrite<MoveSerial>, ReadWrite<Falling>, Without<Collected>, Maybe<CollisionBox>>
                         actors,
                     Change<OnGround> ground, Shared<BlockCollision> blocks);
}
