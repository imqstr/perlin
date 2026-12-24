#include "client/systems/player/system/bedrock/travel/MoveRequestSystem.hpp"

#include "world/movement/BlockSlowdown.hpp"

namespace perlin::movement {
    void requestMove(
        Query<ReadWrite<physics::State>, Has<Travelling>, Without<HeldByTeleport>, Maybe<StuckInBlock>>
            actors,
        Change<MoveRequest> requests, Change<MoveAttempt> attempts, Change<StuckInBlock> stuck) {
        for (const auto [actor, state] : actors.each()) {
            const auto position = physics::PositionOf(state);
            auto velocity = physics::VelocityOf(state);
            attempts.put(actor, {.x = velocity.x, .z = velocity.z, .fromX = position.x, .fromZ = position.z});
            MoveRequest request{velocity};
            if (const auto* block = actors.find<StuckInBlock>(actor)) {
                auto multiplier = block->multiplier;
                physics::bds::ApplyBlockSlowdown(multiplier, request.movement, velocity);
                stuck.remove(actor);
            }
            physics::SetVelocity(state, velocity);
            requests.put(actor, request);
        }
    }
}
