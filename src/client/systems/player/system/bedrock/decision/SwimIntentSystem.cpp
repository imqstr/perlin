#include "client/systems/player/system/bedrock/decision/SwimIntentSystem.hpp"
#include "client/systems/player/system/bedrock/decision/SprintAxis.hpp"

#include <cmath>

namespace perlin::movement {
    namespace {
        bool gapEndsSwim(Headroom headroom, const StickInput& stick, bool inWater) {
            switch (headroom) {
            case Headroom::Sneaking:
                return stick.forward * stick.forward + stick.strafe * stick.strafe < 0.49999997f;
            case Headroom::Crawling:
                return !inWater;
            default:
                return false;
            }
        }

        // The mouth is out of the water and the player looks up steeply.
        bool rises(const LookHeight& look, const BreathBlock* breath) {
            return breath && *breath == BreathBlock::Air && look.y > 0.0f &&
                   std::acos(look.ahead * look.ahead) * 57.295776f > 45.0f;
        }
    }

    void
    requestSwimming(Query<Read<StickInput>, Read<LookHeight>, Read<Headroom>, Without<Swimming>,
                          Maybe<HeadInWater, OpenAbove, SprintWish, TouchesWater, Upright, WasFlying>>
                        walkers,
                    Query<Read<StickInput>, Read<physics::MoveVector>, Read<LookHeight>, Read<Headroom>,
                          Has<Swimming>, Maybe<BreathBlock, Hungry, Passenger, SprintReleased, TouchesWater>>
                        swimmers,
                    Change<SwimRequest> requests, Change<SwimBlocked> blocked) {
        requests.clear();
        blocked.clear();
        for (const auto [actor, stick, look, headroom] : walkers.each()) {
            const bool inWater = walkers.has<TouchesWater>(actor);
            const bool leavesWater = look.y >= 0.15f && walkers.has<OpenAbove>(actor);
            const bool dives =
                walkers.has<HeadInWater, SprintWish>(actor) && !leavesWater && !walkers.has<WasFlying>(actor);
            const bool squeezed = headroom == Headroom::Crawling && inWater && walkers.has<Upright>(actor);
            if (!dives && !squeezed) {
                continue;
            }
            if (gapEndsSwim(headroom, stick, inWater)) {
                blocked.put(actor);
            } else {
                requests.put(actor, SwimRequest::Start);
            }
        }
        for (const auto [actor, stick, move, look, headroom] : swimmers.each()) {
            const bool inWater = swimmers.has<TouchesWater>(actor);
            const bool moves =
                std::sqrt(move.forward * move.forward + move.strafe * move.strafe) >= kSprintAxis;
            const bool stands = headroom == Headroom::Standing &&
                                (!moves || !inWater || rises(look, swimmers.find<BreathBlock>(actor)) ||
                                 swimmers.hasAny<Hungry, Passenger, SprintReleased>(actor));
            const bool gap = gapEndsSwim(headroom, stick, inWater);
            if (gap) {
                blocked.put(actor);
            }
            if (gap || stands) {
                requests.put(actor, SwimRequest::Stop);
            }
        }
    }
}
