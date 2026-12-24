#include "client/systems/player/system/bedrock/travel/MoveSystem.hpp"

#include "world/movement/FallDistance.hpp"
#include "world/movement/MoveFinalization.hpp"

namespace perlin::movement {
    void finishMove(Query<ReadWrite<physics::State>, Read<MoveSweep>> actors) {
        namespace bds = physics::bds;
        for (const auto [actor, state, sweep] : actors.each()) {
            const auto& moved = sweep.resolved.displacement;
            const auto result = bds::FinalizeMove(
                sweep.resolved.box, 0.0f, {sweep.requested[0], sweep.requested[1], sweep.requested[2]},
                {moved[0], moved[1], moved[2]}, physics::VelocityOf(state),
                {.horizontalCollision = state.horizontalCollision,
                 .verticalCollision = state.verticalCollision,
                 .onGround = state.onGround,
                 .collision = state.collision,
                 .horizontalCollisionX = state.horizontalCollisionX,
                 .horizontalCollisionZ = state.horizontalCollisionZ},
                false, sweep.obstacles.preserveHorizontalMotion);
            state.x = result.position.x;
            state.y = result.position.y;
            state.z = result.position.z;
            physics::SetVelocity(state, result.velocity);
            state.box = physics::collision::PhysicsBox(sweep.resolved.box);
            state.hasBox = true;
            state.horizontalCollision = result.flags.horizontalCollision;
            state.horizontalCollisionX = result.flags.horizontalCollisionX;
            state.horizontalCollisionZ = result.flags.horizontalCollisionZ;
            state.verticalCollision = result.flags.verticalCollision;
            state.onGround = result.flags.onGround;
            state.collision = result.flags.collision;
            state.fallDistance =
                bds::FallDistanceAfterMove(state.fallDistance, moved[1], state.onGround, state.inWater);
        }
    }
}
