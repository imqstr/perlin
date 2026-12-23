#pragma once
#include "client/systems/model/component/Actor.hpp"
#include "client/systems/model/component/BlockCollision.hpp"
#include "client/systems/model/component/Collected.hpp"
#include "client/systems/model/component/DroppedItem.hpp"
#include "util/Ecs.hpp"

namespace perlin::entity {
    using namespace ecs;

    void moveDroppedItems(Query<ReadWrite<Actor>, ReadWrite<DroppedItem>, Without<Collected>> items,
                          Shared<BlockCollision> blocks);
    void receiveDroppedItem(Actor& e, DroppedItem& item, const glm::dvec3& pos, bool onGround);
}
