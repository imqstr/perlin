#include "client/systems/player/system/bedrock/travel/JumpDelaySystem.hpp"

#include "world/movement/PhysicsNumerics.hpp"

namespace perlin::movement {
    void resetJumpDelay(Query<Read<JumpInput>, Has<Travelling>> actors, Change<JumpDelay> delays) {
        for (const auto [actor, jump] : actors.each()) {
            if (!jump.held) {
                delays.remove(actor);
            }
        }
    }

    void ageJumpDelay(Query<ReadWrite<JumpDelay>, Has<Travelling>, Without<HeldByTeleport, WasFlying>> actors,
                      Change<JumpDelay> delays) {
        for (const auto [actor, delay] : actors.each()) {
            delay.ticks = physics::bds::TickJumpDelay(delay.ticks);
            if (delay.ticks == 0) {
                delays.remove(actor);
            }
        }
    }
}
