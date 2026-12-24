#include "client/systems/player/system/bedrock/interaction/BreakDelaySystem.hpp"

namespace perlin::interaction {
    void ageBreakDelay(Query<Read<AttackInput>, ReadWrite<BreakClock>, ReadWrite<BreakDelay>> waiting,
                       Change<BreakDelay> delays) {
        for (const auto [actor, attack, clock, delay] : waiting.each()) {
            if (!attack.held) {
                delays.remove(actor);
                continue;
            }
            while (delay.ticks > 0 && clock.elapsed >= BreakClock::kTick) {
                clock.elapsed -= BreakClock::kTick;
                --delay.ticks;
            }
            if (delay.ticks == 0) {
                delays.remove(actor);
            }
        }
    }
}
