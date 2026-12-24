#include "client/systems/player/system/bedrock/travel/LevitationSystem.hpp"

#include "world/movement/VerticalMotion.hpp"

namespace perlin::movement {
    void levitate(Query<ReadWrite<physics::State>, Read<StatusEffects>, Has<Travelling>,
                        Without<FlightTravel, HeldByTeleport>>
                      actors) {
        for (const auto [actor, state, status] : actors.each()) {
            if (status.levitation > 0) {
                state.vy = physics::bds::LevitateVelocity(static_cast<float>(state.vy), status.levitation);
            }
        }
    }
}
