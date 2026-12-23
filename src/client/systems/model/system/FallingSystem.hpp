#pragma once
#include "client/systems/model/component/Actor.hpp"
#include "client/systems/model/component/BlockCollision.hpp"
#include "client/systems/model/component/Collected.hpp"
#include "client/systems/model/component/Falling.hpp"
#include "util/Ecs.hpp"

namespace perlin::entity {
    using namespace ecs;

    void fall(Query<ReadWrite<Actor>, ReadWrite<Falling>, Without<Collected>> actors,
              Shared<BlockCollision> blocks);
    void receiveFalling(Actor& e, Falling& falling, const glm::dvec3& pos, bool onGround);
    void placeFalling(Actor& e, Falling& falling, const glm::dvec3& pos, bool onGround);
    // False while the TNT has no free position to stand on.
    bool liftOutOfBlocks(Actor& e, Falling& falling, const BlockCollision& blocks);
}
