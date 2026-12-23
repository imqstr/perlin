#include "client/systems/player/correction/MovementFlagCorrection.hpp"

#include <algorithm>
#include <iterator>

namespace perlin::movement {
    namespace {
        // The tick the flags belong to, or the end when they apply now. An older stamp counts from the
        // oldest tick of the window.
        size_t stampedTick(const PredictedTicks& history, int rewindWindow, uint64_t stamp) {
            const auto& ticks = history.ticks;
            if (stamp == 0 || rewindWindow <= 1 || ticks.empty()) {
                return ticks.size();
            }
            const size_t window = std::min(static_cast<size_t>(rewindWindow), ticks.size());
            const auto oldest = ticks.end() - static_cast<std::ptrdiff_t>(window);
            const auto later = std::ranges::upper_bound(oldest, ticks.end(), stamp, {}, &PredictedTick::tick);
            return static_cast<size_t>((later == oldest ? oldest : std::prev(later)) - ticks.begin());
        }

        bool endsGlide(const physics::State& state) {
            return state.onGround || state.inWater;
        }
    }

    MovementFlagCorrection correctMovementFlags(PredictedTicks& history, int rewindWindow,
                                                const session::MovementFlagUpdate& update, MovementFlags now,
                                                const physics::State& state) {
        auto& ticks = history.ticks;
        MovementFlagCorrection result{.firstReplayed = ticks.size(), .sprinting = {}, .gliding = {}};
        const size_t stamped = stampedTick(history, rewindWindow, update.tick);
        const bool known = stamped < ticks.size();
        // The speed boost stays as it is: only our own start or stop changes it.
        if (update.sprinting != (known ? ticks[stamped].orders.has<Sprinting>() : now.sprinting)) {
            result.sprinting = update.sprinting;
        }
        const bool predicted = known ? ticks[stamped].orders.has<Gliding>() : now.gliding;
        if (predicted == update.gliding) {
            return result;
        }
        size_t i = known ? stamped + 1 : ticks.size();
        for (; i < ticks.size() && ticks[i].orders.has<Gliding>() == predicted; ++i) {
            if (update.gliding && endsGlide(ticks[i].before.get<physics::State>())) {
                break;
            }
            ticks[i].orders.set<Gliding>(update.gliding);
            ticks[i].orders.set<Swimming>(false);
            result.firstReplayed = std::min(result.firstReplayed, i);
        }
        if (i == ticks.size() && now.gliding == predicted && !(update.gliding && endsGlide(state))) {
            result.gliding = update.gliding;
        }
        return result;
    }
}
