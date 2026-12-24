#include "client/systems/player/system/bedrock/decision/SwimIntentSystem.hpp"
#include "client/systems/player/system/bedrock/decision/SprintAxis.hpp"

#include <cmath>

namespace perlin::movement {
    namespace {
        bool gapEndsSwim(Headroom headroom, const StickInput& stick, const physics::State& state) {
            switch (headroom) {
            case Headroom::Sneaking:
                return stick.forward * stick.forward + stick.strafe * stick.strafe < 0.49999997f;
            case Headroom::Crawling:
                return !state.inWater;
            default:
                return false;
            }
        }
    }

    void requestSwimming(Query<Read<StickInput>, Read<LookHeight>, Read<Headroom>, Read<physics::State>,
                               Without<Swimming>, Maybe<Flying, HeadInWater, OpenAbove, SprintWish, Upright>>
                             walkers,
                         Query<Read<StickInput>, Read<physics::MoveVector>, Read<Headroom>,
                               Read<physics::State>, Has<Swimming>, Maybe<Hungry, Passenger, TouchesWater>>
                             swimmers,
                         Change<SwimRequest> requests, Change<SwimBlocked> blocked) {
        requests.clear();
        blocked.clear();
        for (const auto [actor, stick, look, headroom, state] : walkers.each()) {
            const bool leavesWater = look.y >= 0.15f && walkers.has<OpenAbove>(actor);
            const bool dives =
                walkers.has<HeadInWater, SprintWish>(actor) && !leavesWater && !walkers.has<Flying>(actor);
            const bool squeezed =
                headroom == Headroom::Crawling && state.inWater && walkers.has<Upright>(actor);
            if (!dives && !squeezed) {
                continue;
            }
            if (gapEndsSwim(headroom, stick, state)) {
                blocked.put(actor);
            } else {
                requests.put(actor, SwimRequest::Start);
            }
        }
        for (const auto [actor, stick, move, headroom, state] : swimmers.each()) {
            const bool moves =
                std::sqrt(move.forward * move.forward + move.strafe * move.strafe) >= kSprintAxis;
            const bool stands =
                headroom == Headroom::Standing &&
                (!moves || !swimmers.has<TouchesWater>(actor) || swimmers.hasAny<Hungry, Passenger>(actor));
            const bool gap = gapEndsSwim(headroom, stick, state);
            if (gap) {
                blocked.put(actor);
            }
            if (gap || stands) {
                requests.put(actor, SwimRequest::Stop);
            }
        }
    }
}
