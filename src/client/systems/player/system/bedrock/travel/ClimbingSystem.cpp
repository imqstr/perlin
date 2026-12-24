#include "client/systems/player/system/bedrock/travel/ClimbingSystem.hpp"

#include "client/systems/player/system/bedrock/travel/Posture.hpp"
#include "world/movement/FallDistance.hpp"

#include <cmath>

namespace perlin::movement {
    namespace {
        constexpr float kSpeed = 0.2f;
    }

    void senseClimbing(Query<Read<physics::State>, Read<ClimbAbility>> actors, Shared<Terrain> terrain,
                       Change<Climbing> climbing) {
        for (const auto [actor, state, ability] : actors.each()) {
            climbing.set(actor, ability.climbs(terrain->blocks->Query(
                                    static_cast<int>(std::floor(state.x)),
                                    static_cast<int>(std::floor(static_cast<float>(state.y))),
                                    static_cast<int>(std::floor(state.z)))));
        }
    }

    void holdLadder(Query<ReadWrite<physics::State>, Read<ClimbAbility>, Has<Travelling>> actors,
                    Shared<Terrain> terrain) {
        for (const auto [actor, state, ability] : actors.each()) {
            const auto feet = physics::FeetBlock(state, *terrain->blocks);
            state.onClimbable = ability.climbs(feet);
            physics::bds::ResetClimbingFallDistance(state.fallDistance, ability.walls, ability.ladders,
                                                    feet.climbable, feet.powderSnow, ability.powderSnow);
        }
    }

    void climbUp(Query<ReadWrite<physics::State>, Read<JumpRequest>, Without<HeldByTeleport>> actors) {
        for (const auto [actor, state, request] : actors.each()) {
            if (request == JumpRequest::Climb) {
                state.vy = kSpeed;
            }
        }
    }

    void slowOnLadder(Query<ReadWrite<physics::State>, Has<WalkTravel>, Maybe<Flying, SneakInput>> actors,
                      Shared<Terrain> terrain) {
        for (const auto [actor, state] : actors.each()) {
            if (!state.onClimbable) {
                continue;
            }
            if (static_cast<float>(state.vy) < -kSpeed) {
                state.vy = -kSpeed;
            }
            if (sneaks(actors, actor) && state.vy < 0 &&
                physics::FeetBlock(state, *terrain->blocks).climbable) {
                state.vy = 0;
            }
        }
    }

    void climbWalls(Query<ReadWrite<physics::State>, Read<ClimbAbility>, Has<WalkTravel>> actors,
                    Shared<Terrain> terrain, Change<ClimbsWall> climbers) {
        for (const auto [actor, state, ability] : actors.each()) {
            if (state.horizontalCollision && ability.climbs(physics::FeetBlock(state, *terrain->blocks))) {
                state.vy = kSpeed;
                climbers.put(actor);
            }
        }
    }
}
