#include "client/systems/player/system/bedrock/travel/SneakEdgeSystem.hpp"

#include "world/movement/Sneak.hpp"

namespace perlin::movement {
    void stopAtEdge(Query<ReadWrite<physics::State>, ReadWrite<MoveSweep>, Read<physics::Attributes>,
                          Read<SneakInput>, Without<FlightTravel, Flying>, Maybe<Tempted>>
                        actors) {
        constexpr uint8_t kTempted = 0x40;
        for (const auto [actor, state, sweep, attributes, sneak] : actors.each()) {
            bool asks = false;
            if (!physics::bds::ShouldClipSneak(actors.has<Tempted>(actor) ? kTempted : 0, sneak.held,
                                               state.onGround, asks)) {
                continue;
            }
            const auto velocity = physics::VelocityOf(state);
            const auto clipped =
                physics::bds::ClipSneakMovement(sweep.start, attributes.maxAutoStep, sweep.requested,
                                                {velocity.x, velocity.y, velocity.z}, sweep.obstacles.boxes);
            sweep.requested = clipped.movement;
            physics::SetVelocity(state, {clipped.velocity[0], clipped.velocity[1], clipped.velocity[2]});
        }
    }
}
