#include "client/systems/player/correction/MovementFlagCorrection.hpp"

#include <algorithm>
#include <iterator>

namespace perlin::movement {
    namespace {
        // The tick the update belongs to, or the end when it applies now. An older stamp counts from the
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

        // Writes the flag into the ticks after the stamped one and returns whether it also counts now.
        template <class Flag, class Prevented>
        bool correctFlag(PredictedTicks& history, size_t stamped, bool wanted, bool now,
                         size_t& firstReplayed, const Prevented& prevented) {
            auto& ticks = history.ticks;
            const bool predicted = stamped < ticks.size() ? ticks[stamped].orders.has<Flag>() : now;
            if (predicted == wanted) {
                return false;
            }
            size_t i = std::min(stamped + 1, ticks.size());
            for (; i < ticks.size() && ticks[i].orders.has<Flag>() == predicted; ++i) {
                if (prevented(ticks[i])) {
                    break;
                }
                ticks[i].orders.set<Flag>(wanted);
                firstReplayed = std::min(firstReplayed, i);
            }
            return i == ticks.size() && now == predicted;
        }

        bool samePose(const Orders& a, const Orders& b) {
            const auto crouches = [](const Orders& orders) {
                return orders.has<ForcedSneak>() ||
                       (orders.has<SneakInput>() && orders.get<SneakInput>().held && !orders.has<Flying>());
            };
            return a.has<Swimming>() == b.has<Swimming>() && a.has<Crawling>() == b.has<Crawling>() &&
                   a.has<Gliding>() == b.has<Gliding>() && crouches(a) == crouches(b);
        }
    }

    MovementFlagCorrection correctMovementFlags(PredictedTicks& history, int rewindWindow,
                                                const session::MovementFlagUpdate& update, MovementFlags now,
                                                const physics::State& state) {
        auto& ticks = history.ticks;
        MovementFlagCorrection result{
            .firstReplayed = ticks.size(), .sprinting = {}, .gliding = {}, .swimming = {}, .crawling = {}};
        const size_t stamped = stampedTick(history, rewindWindow, update.tick);
        // The speed boost stays as it is: only our own start or stop changes it.
        if (update.sprinting !=
            (stamped < ticks.size() ? ticks[stamped].orders.has<Sprinting>() : now.sprinting)) {
            result.sprinting = update.sprinting;
        }
        const auto freely = [](const PredictedTick&) {
            return false;
        };
        const auto lands = [&](PredictedTick& tick) {
            if (update.gliding && endsGlide(tick.before.get<physics::State>())) {
                return true;
            }
            tick.orders.set<Swimming>(false);
            return false;
        };
        if (correctFlag<Swimming>(history, stamped, update.swimming, now.swimming, result.firstReplayed,
                                  freely)) {
            result.swimming = update.swimming;
        }
        if (update.crawling && correctFlag<Crawling>(history, stamped, *update.crawling, now.crawling,
                                                     result.firstReplayed, freely)) {
            result.crawling = update.crawling;
        }
        if (correctFlag<Gliding>(history, stamped, update.gliding, now.gliding, result.firstReplayed,
                                 lands) &&
            !(update.gliding && endsGlide(state))) {
            result.gliding = update.gliding;
        }
        return result;
    }

    BodySizeCorrection correctBodySize(PredictedTicks& history, int rewindWindow,
                                       const session::BodySizeUpdate& update) {
        auto& ticks = history.ticks;
        BodySizeCorrection result{.firstReplayed = ticks.size(), .applies = true};
        const size_t stamped = stampedTick(history, rewindWindow, update.tick);
        if (stamped == ticks.size()) {
            return result;
        }
        if (ticks[stamped].after.get<physics::State>().collisionHeight == update.height) {
            result.applies = false;
            return result;
        }
        for (size_t i = stamped + 1; i < ticks.size(); ++i) {
            if (!samePose(ticks[i - 1].orders, ticks[i].orders)) {
                result.applies = false;
                break;
            }
            ticks[i].orders.edit<GivenSize>() = {update.width, update.height};
            result.firstReplayed = std::min(result.firstReplayed, i);
        }
        return result;
    }
}
