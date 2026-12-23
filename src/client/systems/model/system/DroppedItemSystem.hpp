#pragma once
#include "client/systems/model/component/BlockCollision.hpp"
#include "client/systems/model/component/Collected.hpp"
#include "client/systems/model/component/DroppedItem.hpp"
#include "client/systems/model/component/MoveSerial.hpp"
#include "client/systems/model/component/OnGround.hpp"
#include "client/systems/model/component/Transform.hpp"
#include "client/systems/model/component/Velocity.hpp"
#include "util/Ecs.hpp"

namespace perlin::entity {
    using namespace ecs;

    void moveDroppedItems(Query<ReadWrite<Transform>, ReadWrite<Velocity>, ReadWrite<MoveSerial>,
                                ReadWrite<DroppedItem>, Without<Collected>>
                              items,
                          Change<OnGround> ground, Shared<BlockCollision> blocks);
    void receiveDroppedItem(Velocity& velocity, DroppedItem& item, const glm::dvec3& pos, bool onGround);
}
