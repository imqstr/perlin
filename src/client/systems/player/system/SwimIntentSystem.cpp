#include "client/systems/player/system/SwimIntentSystem.hpp"

namespace perlin::movement {
    namespace {
        bool gapEndsSwim(Headroom headroom, const SwimInput& input, const physics::State& state) {
            switch (headroom) {
            case Headroom::Sneaking:
                return !input.pushes;
            case Headroom::Crawling:
                return !state.inWater;
            default:
                return false;
            }
        }
    }

    void requestSwimming(
        Query<Read<SwimInput>, Read<Headroom>, Read<physics::State>, Without<Swimming>,
              Maybe<Flying, Upright>>
            walkers,
        Query<Read<SwimInput>, Read<Headroom>, Read<physics::State>, Has<Swimming>, Maybe<Passenger>>
            swimmers,
        Change<SwimRequest> requests, Change<SwimBlocked> blocked) {
        requests.clear();
        blocked.clear();
        for (const auto [actor, input, headroom, state] : walkers.each()) {
            const bool dives =
                input.headInWater && input.canDive && input.sprints && !walkers.has<Flying>(actor);
            const bool squeezed =
                headroom == Headroom::Crawling && state.inWater && walkers.has<Upright>(actor);
            if (!dives && !squeezed) {
                continue;
            }
            if (gapEndsSwim(headroom, input, state)) {
                blocked.put(actor);
            } else {
                requests.put(actor, SwimRequest::Start);
            }
        }
        for (const auto [actor, input, headroom, state] : swimmers.each()) {
            const bool stands =
                headroom == Headroom::Standing &&
                (!input.moves || input.hungry || !input.touchesWater || swimmers.has<Passenger>(actor));
            const bool gap = gapEndsSwim(headroom, input, state);
            if (gap) {
                blocked.put(actor);
            }
            if (gap || stands) {
                requests.put(actor, SwimRequest::Stop);
            }
        }
    }
}
