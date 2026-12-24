#include "client/systems/player/system/bedrock/travel/MovementEffectSystem.hpp"

namespace perlin::movement {
    void startMovementEffects(
        Query<ReadWrite<physics::bds::MovementEffects>, Read<StartingEffects>, Has<Simulated>> actors) {
        for (const auto [actor, active, starting] : actors.each()) {
            for (const auto& effect : starting.effects) {
                physics::bds::ApplyMovementEffect(active, effect);
            }
        }
    }

    void ageMovementEffects(Query<ReadWrite<physics::bds::MovementEffects>, Has<Simulated>> actors) {
        for (const auto [actor, active] : actors.each()) {
            physics::bds::TickMovementEffects(active);
        }
    }
}
