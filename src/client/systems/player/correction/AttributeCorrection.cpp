#include "client/systems/player/correction/AttributeCorrection.hpp"

#include "client/systems/multiplayer/GameSession.hpp"

#include <algorithm>
#include <limits>
#include <string_view>

namespace perlin::movement {
    namespace {
        enum Attribute : size_t { Walking, Underwater, Lava, AirDrag, Other };

        Attribute attributeNamed(std::string_view name) {
            constexpr std::string_view names[]{"minecraft:movement", "minecraft:underwater_movement",
                                               "minecraft:lava_movement", "minecraft:air_drag_modifier"};
            return static_cast<Attribute>(std::ranges::find(names, name) - std::begin(names));
        }

        float valueOf(const physics::Attributes& attributes, Attribute attribute) {
            switch (attribute) {
            case Walking:
                return attributes.speed;
            case Underwater:
                return attributes.underwaterSpeed.value_or(0.02f);
            case Lava:
                return attributes.lavaSpeed;
            default:
                return attributes.airDrag.value_or(0.0f);
            }
        }

        void setSwimmingSpeeds(PredictedTick& tick, const session::AttributeUpdate& update) {
            for (const auto& entry : update.attributes) {
                const Attribute attribute = attributeNamed(entry.name);
                if (attribute == Other) {
                    continue;
                }
                tick.attributePresence[attribute] = true;
                auto& attributes = tick.orders.edit<physics::Attributes>();
                if (attribute == Underwater) {
                    attributes.underwaterSpeed = entry.current;
                } else if (attribute == Lava) {
                    attributes.lavaSpeed = entry.current;
                } else if (attribute == AirDrag) {
                    attributes.airDrag = entry.current;
                }
            }
        }

        void setWalkingSpeed(session::MovementAttributeState& movement,
                             const session::AttributeUpdate& update, const PredictedTick& tick) {
            for (const auto& entry : update.attributes) {
                if (attributeNamed(entry.name) == Walking) {
                    GameSession::ApplyMovementAttribute(movement, entry, tick.effects);
                }
            }
        }

        void rewrite(PredictedTicks& history, size_t from, const session::AttributeUpdate& update) {
            auto& ticks = history.ticks;
            auto movement = ticks[from].movementAttribute;
            // The snapshot comes before the sprint of its frame starts or stops.
            movement.sprinting = ticks[from - 1].orders.has<Sprinting>();
            setWalkingSpeed(movement, update, ticks[from]);
            setSwimmingSpeeds(ticks[from], update);
            for (size_t i = from + 1; i < ticks.size(); ++i) {
                const auto& earlier = ticks[i - 1].orders.get<physics::Attributes>();
                auto& attributes = ticks[i].orders.edit<physics::Attributes>();
                attributes.underwaterSpeed = earlier.underwaterSpeed;
                attributes.lavaSpeed = earlier.lavaSpeed;
                attributes.airDrag = earlier.airDrag;
                ticks[i].attributePresence = ticks[i - 1].attributePresence;
                for (const auto& later : ticks[i].attributeUpdates) {
                    setSwimmingSpeeds(ticks[i], later);
                }
            }
            ticks[from].attributeUpdates.push_back(update);
            recomputeSpeed(history, from, std::move(movement));
        }
    }

    size_t recomputeSpeed(PredictedTicks& history, size_t from, session::MovementAttributeState movement) {
        size_t changed = history.ticks.size();
        for (size_t i = from; i < history.ticks.size(); ++i) {
            PredictedTick& tick = history.ticks[i];
            if (i != from) {
                for (const auto& later : tick.attributeUpdates) {
                    setWalkingSpeed(movement, later, tick);
                }
            }
            auto& attributes = tick.orders.edit<physics::Attributes>();
            const float speed = GameSession::PredictedMovementSpeed(movement, tick.orders.has<Sprinting>(),
                                                                    tick.freeze, tick.effects);
            if (speed != attributes.speed) {
                changed = std::min(changed, i);
            }
            attributes.speed = speed;
            tick.movementAttribute = movement;
        }
        return changed;
    }

    AttributeCorrection correctAttributes(PredictedTicks& history, UpcomingUpdates& upcoming,
                                          std::vector<session::AttributeUpdate> updates, uint64_t lastSent) {
        auto& ticks = history.ticks;
        AttributeCorrection result{.firstReplayed = ticks.size(), .changes = {}};
        bool corrected = false;
        for (auto& update : updates) {
            std::erase_if(update.attributes, [](const auto& entry) {
                return attributeNamed(entry.name) == Other;
            });
            if (update.attributes.empty()) {
                continue;
            }

            // The game compares the tick after the stamp, and only when it still has the stamped one.
            const bool stamped = update.tick != 0 && update.tick != std::numeric_limits<uint64_t>::max();
            const bool retained = stamped && std::ranges::contains(ticks, update.tick, &PredictedTick::tick);
            const auto next =
                retained ? std::ranges::find(ticks, update.tick + 1, &PredictedTick::tick) : ticks.end();
            const auto boundary = static_cast<size_t>(next - ticks.begin());
            const bool newest = retained && next == ticks.end() && ticks.back().tick == update.tick &&
                                update.tick == lastSent;
            if (next == ticks.end() && !newest) {
                result.changes.push_back(update);
                upcoming.attributes.push_back(std::move(update));
                continue;
            }

            const PredictedTick& compared = newest ? ticks.back() : *next;
            session::AttributeUpdate live{update.tick, {}, update.effects};
            for (const auto& entry : update.attributes) {
                const Attribute attribute = attributeNamed(entry.name);
                if (corrected || !compared.attributePresence[attribute] ||
                    entry.current != valueOf(compared.orders.get<physics::Attributes>(), attribute)) {
                    live.attributes.push_back(entry);
                }
            }
            if (live.attributes.empty()) {
                continue;
            }
            result.changes.push_back(std::move(live));
            corrected = true;
            if (newest) {
                upcoming.attributes.push_back(std::move(update));
                continue;
            }
            rewrite(history, boundary, update);
            result.firstReplayed = std::min(result.firstReplayed, boundary);
        }
        return result;
    }
}
