#include "client/systems/player/system/bedrock/travel/LandingSystem.hpp"

#include "client/systems/player/system/bedrock/travel/Posture.hpp"
#include "world/movement/Landing.hpp"
#include "world/movement/Support.hpp"

#include <cmath>
#include <limits>
#include <optional>

namespace perlin::movement {
    namespace bds = physics::bds;

    namespace {
        bds::LandingSurface surfaceBelow(const MoveSweep& sweep) {
            const auto below = bds::SelectSupportingShape(sweep.resolved.box, sweep.obstacles.boxes).index;
            switch (below ? sweep.obstacles.surfaces[*below] : 0) {
            case 1:
                return bds::LandingSurface::Slime;
            case 2:
                return bds::LandingSurface::Bed;
            default:
                return bds::LandingSurface::Ordinary;
            }
        }
    }

    void hitBlocks(Query<ReadWrite<physics::State>, Read<MoveSweep>,
                         Maybe<FlightTravel, Flying, Restitution, SneakInput>>
                       actors,
                   Change<Restitution> restitutions) {
        for (const auto [actor, state, sweep] : actors.each()) {
            const float missing = std::fabs(sweep.requested[1] - sweep.resolved.displacement[1]);
            if (!(missing > std::numeric_limits<float>::epsilon())) {
                continue;
            }
            const bool sneaking =
                actors.has<FlightTravel>(actor) ? holdsSneak(actors, actor) : sneaks(actors, actor);
            const auto* earlier = actors.find<Restitution>(actor);
            auto restitution = earlier ? std::optional(earlier->velocity) : std::nullopt;
            bds::VerticalCollision(physics::VelocityOf(state), physics::PositionOf(state),
                                   surfaceBelow(sweep), sneaking, false, false, true, restitution);
            state.vy = 0.0f;
            if (restitution) {
                restitutions.put(actor, {*restitution});
            }
        }
    }

    void
    bounce(Query<ReadWrite<physics::State>, Read<Restitution>, Read<MoveSweep>, Maybe<FlightTravel>> actors,
           Change<Restitution> restitutions, Change<BounceGravity> gravities) {
        for (const auto [actor, state, restitution, sweep] : actors.each()) {
            physics::SetVelocity(state,
                                 bds::ApplyRestitution(physics::VelocityOf(state), restitution.velocity));
            const auto correction = bds::RequestGravityCorrection(restitution.velocity.y, sweep.requested[1],
                                                                  sweep.resolved.displacement[1]);
            if (correction && !actors.has<FlightTravel>(actor)) {
                gravities.put(actor, {*correction});
            }
            restitutions.remove(actor);
        }
    }
}
