#pragma once
#include <entt/entity/registry.hpp>
#include <glm/glm.hpp>

namespace perlin::entity {
    struct Actor;
    struct DroppedItem;

    void moveDroppedItems(entt::registry& world);
    void receiveDroppedItem(Actor& e, DroppedItem& item, const glm::dvec3& pos, bool onGround);
}
