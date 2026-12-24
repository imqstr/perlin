#include "client/systems/player/correction/EffectCorrection.hpp"

#include "client/systems/player/correction/AttributeCorrection.hpp"
#include "world/movement/StatusEffect.hpp"

#include <algorithm>

namespace perlin::movement {
    namespace {
        using Effect = std::optional<session::EffectState>;

        session::EffectUpdate received(session::EffectUpdate update, uint64_t tick) {
            const uint64_t before = tick > 0 ? tick - 1 : 0;
            if (update.tick == 0) {
                update.tick = before;
            }
            return aged(update, before);
        }

        Effect find(const std::vector<session::EffectState>& effects, int id) {
            const auto found = std::ranges::find(effects, id, &session::EffectState::id);
            return found == effects.end() ? std::nullopt : std::optional{*found};
        }

        void store(std::vector<session::EffectState>& effects, int id, const Effect& value) {
            const auto found = std::ranges::find(effects, id, &session::EffectState::id);
            if (!value) {
                if (found != effects.end()) {
                    effects.erase(found);
                }
            } else if (found == effects.end()) {
                effects.push_back(*value);
            } else {
                *found = *value;
            }
        }

        Effect merge(const Effect& current, const session::EffectUpdate& update) {
            if (!update.active) {
                return std::nullopt;
            }
            physics::bds::StatusEffectValue value{update.amplifier, update.duration, update.ambient,
                                                  update.particles};
            if (current && current->ticks != 0) {
                value = physics::bds::MergeStatusEffect(
                    {current->amplifier, current->ticks, current->ambient, current->particles}, value);
            }
            if (value.duration == 0) {
                return std::nullopt;
            }
            return session::EffectState{update.id, value.amplifier, value.duration, value.ambient,
                                        value.particles};
        }

        bool changeStatus(StatusEffects& status, int id, const Effect& effect) {
            const int level = effect ? effect->amplifier + 1 : 0;
            switch (id) {
            case 8:
                return std::exchange(status.jumpBoost, level) != level;
            case 24:
                return std::exchange(status.levitation, level) != level;
            case 27:
                return std::exchange(status.slowFalling, effect.has_value()) != effect.has_value();
            case 33:
                return std::exchange(status.weaving, effect.has_value()) != effect.has_value();
            default:
                return false;
            }
        }

        // The merged effect is carried on, not the packet: a weaker update that was ignored must stay
        // ignored when the stronger effect ends.
        size_t rewrite(PredictedTicks& history, size_t from, const session::EffectUpdate& update) {
            auto& ticks = history.ticks;
            size_t changed = ticks.size();
            Effect effect = find(ticks[from].effects, update.id);
            ticks[from].effectUpdates.push_back(update);
            for (size_t i = from; i < ticks.size(); ++i) {
                PredictedTick& tick = ticks[i];
                if (i == from) {
                    effect = merge(effect, update);
                } else {
                    if (effect) {
                        effect->ticks =
                            physics::bds::StatusEffectTicksAt(effect->ticks, ticks[i - 1].tick, tick.tick);
                        if (effect->ticks == 0) {
                            effect.reset();
                        }
                    }
                    for (const auto& later : tick.effectUpdates) {
                        if (later.id == update.id) {
                            effect = merge(effect, later);
                        }
                    }
                }
                store(tick.effects, update.id, effect);
                if (changeStatus(tick.orders.edit<StatusEffects>(), update.id, effect)) {
                    changed = std::min(changed, i);
                }
            }
            return changed;
        }
    }

    session::EffectUpdate aged(session::EffectUpdate update, uint64_t tick) {
        update.duration = physics::bds::StatusEffectTicksAt(update.duration, update.tick, tick);
        update.tick = tick;
        return update;
    }

    size_t correctEffects(PredictedTicks& history, UpcomingUpdates& upcoming,
                          std::span<const session::EffectUpdate> updates, uint64_t lastSent) {
        auto& ticks = history.ticks;
        size_t first = ticks.size();
        size_t speedFrom = ticks.size();
        for (const auto& update : updates) {
            const auto next = std::ranges::find_if(ticks, [&](const PredictedTick& tick) {
                return physics::bds::ReplaysStatusEffectAt(update.tick, tick.tick);
            });
            if (next == ticks.end()) {
                upcoming.effects.push_back(received(update, lastSent + 1));
                continue;
            }
            const auto from = static_cast<size_t>(next - ticks.begin());
            first = std::min(first, rewrite(history, from, received(update, next->tick)));
            if (std::ranges::contains(physics::bds::kEffectSpeedModifiers, update.id,
                                      &physics::bds::EffectSpeedModifier::effectId)) {
                speedFrom = std::min(speedFrom, from);
            }
        }
        if (speedFrom < ticks.size()) {
            first = std::min(first, recomputeSpeed(history, speedFrom, ticks[speedFrom].movementAttribute));
        }
        return first;
    }

    size_t correctMovementEffects(PredictedTicks& history, UpcomingUpdates& upcoming,
                                  std::span<const session::ServerMovementEffect> effects) {
        auto& ticks = history.ticks;
        size_t first = ticks.size();
        for (const auto& effect : effects) {
            const physics::bds::MovementEffect entry{effect.tick, effect.duration < -1 ? 0 : effect.duration,
                                                     static_cast<int32_t>(effect.type), true};
            const auto next = std::ranges::find_if(ticks, [&](const PredictedTick& tick) {
                return tick.tick > std::max(effect.tick, ticks.front().tick);
            });
            if (next == ticks.end()) {
                upcoming.movementEffects.push_back(entry);
                continue;
            }
            next->orders.edit<StartingEffects>().effects.push_back(entry);
            first = std::min(first, static_cast<size_t>(next - ticks.begin()));
        }
        return first;
    }
}
