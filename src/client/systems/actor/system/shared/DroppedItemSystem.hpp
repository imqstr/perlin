#pragma once
#include "client/systems/actor/component/shared/BlockCollision.hpp"
#include "client/systems/actor/component/shared/Collected.hpp"
#include "client/systems/actor/component/shared/DroppedItem.hpp"
#include "client/systems/actor/component/shared/MoveSerial.hpp"
#include "client/systems/actor/component/shared/OnGround.hpp"
#include "client/systems/actor/component/shared/Transform.hpp"
#include "client/systems/actor/component/shared/Velocity.hpp"
#include "util/Ecs.hpp"

namespace perlin::entity {
    using namespace ecs;

    void moveDroppedItems(Query<ReadWrite<Transform>, ReadWrite<Velocity>, ReadWrite<MoveSerial>,
                                ReadWrite<DroppedItem>, Without<Collected>>
                              items,
                          Change<OnGround> ground, Shared<BlockCollision> blocks);
    void receiveDroppedItem(Velocity& velocity, DroppedItem& item, const glm::dvec3& pos, bool onGround);
}
