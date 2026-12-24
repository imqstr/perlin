#include "client/systems/player/system/bedrock/travel/StickySurfaceSystem.hpp"

#include "client/systems/player/system/bedrock/travel/Posture.hpp"

#include <cmath>

namespace perlin::movement {
    void slowOnStickySurface(Query<ReadWrite<physics::State>, Has<Travelling>,
                                   Without<FlightTravel, HeldByTeleport>, Maybe<Flying, SneakInput>>
                                 actors,
                             Shared<Terrain> terrain) {
        using physics::bds::detail::Round;
        for (const auto [actor, state] : actors.each()) {
            const auto velocity = physics::VelocityOf(state);
            if (!state.onGround || sneaks(actors, actor) || velocity.y >= 0.1f) {
                continue;
            }
            const auto surface = terrain->blocks
                                     ->Query(static_cast<int>(std::floor(state.x)),
                                             static_cast<int>(std::floor(state.y - 0.5)),
                                             static_cast<int>(std::floor(state.z)))
                                     .surface;
            if (surface == 1 || surface == 3) {
                const float retention = Round(Round(std::fabs(velocity.y) * 0.2f) + 0.4f);
                state.vx = velocity.x * retention;
                state.vz = velocity.z * retention;
            }
        }
    }
}
