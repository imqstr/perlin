#pragma once
#include "client/systems/model/component/shared/BlockCollision.hpp"
#include "client/systems/model/component/shared/Collected.hpp"
#include "client/systems/model/component/shared/DroppedItem.hpp"
#include "client/systems/model/component/shared/MoveSerial.hpp"
#include "client/systems/model/component/shared/OnGround.hpp"
#include "client/systems/model/component/shared/Transform.hpp"
#include "client/systems/model/component/shared/Velocity.hpp"
#include "util/Ecs.hpp"

namespace perlin::entity {
    using namespace ecs;

    void moveDroppedItems(Query<ReadWrite<Transform>, ReadWrite<Velocity>, ReadWrite<MoveSerial>,
                                ReadWrite<DroppedItem>, Without<Collected>>
                              items,
                          Change<OnGround> ground, Shared<BlockCollision> blocks);
    void receiveDroppedItem(Velocity& velocity, DroppedItem& item, const glm::dvec3& pos, bool onGround);
}
