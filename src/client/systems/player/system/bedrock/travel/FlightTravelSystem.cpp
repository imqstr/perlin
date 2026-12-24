#include "client/systems/player/system/bedrock/travel/FlightTravelSystem.hpp"

#include "client/systems/player/system/bedrock/travel/Hover.hpp"
#include "world/movement/VerticalMotion.hpp"

#include <limits>

namespace perlin::movement {
    void
    steerFlight(Query<ReadWrite<physics::State>, Read<physics::MoveVector>, Read<FlySpeed>, Read<JumpInput>,
                      Read<SneakInput>, Has<Flying, Travelling>, Without<HeldByTeleport>, Maybe<Creative>>
                    flyers) {
        for (const auto [actor, state, move, speed, jump, sneak] : flyers.each()) {
            state.vy = physics::bds::FlyingControl(static_cast<float>(state.vy), speed.vertical, hovers(move),
                                                   flyers.has<Creative>(actor), jump.held, sneak.held);
        }
    }

    void leaveGround(Query<ReadWrite<physics::State>, Has<FlightTravel>> flyers) {
        for (const auto [actor, state] : flyers.each()) {
            if (state.onGround && state.vy == 0) {
                state.vy = std::numeric_limits<float>::denorm_min();
            }
        }
    }

    void
    flyThroughBlocks(Query<ReadWrite<physics::State>, Read<MoveRequest>, Has<FlightTravel, NoClip>> flyers,
                     Change<MoveRequest> requests, Change<JumpDelay> delays) {
        for (const auto [actor, state, request] : flyers.each()) {
            state.hasBox = false;
            state.x = static_cast<float>(state.x + request.movement.x);
            state.y = static_cast<float>(state.y + request.movement.y);
            state.z = static_cast<float>(state.z + request.movement.z);
            if (state.horizontalCollision && state.horizontalCollisionX) {
                state.vx = 0;
            }
            if (state.horizontalCollision && state.horizontalCollisionZ) {
                state.vz = 0;
            }
            if (state.verticalCollision) {
                state.vy = 0;
            }
            delays.remove(actor);
            requests.remove(actor);
        }
    }
}
