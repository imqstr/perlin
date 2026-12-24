#include "client/systems/player/system/bedrock/interaction/BreakStartActionSystem.hpp"

#include <algorithm>

namespace perlin::interaction {
    void applyBreakStart(Query<Read<StartBreakRequest>, Read<MiningSpeed>, ReadWrite<BreakClock>> starting,
                         Change<StartBreakRequest> requests, Change<BreakingBlock> breaking) {
        for (const auto [actor, request, speed, clock] : starting.each()) {
            breaking.put(actor, {.cell = request.cell, .face = request.face, .block = request.block});
            if (request.startsAtZero) {
                clock.elapsed = 0.0;
            } else {
                clock.elapsed =
                    speed.instant ? BreakClock::kTick : std::min(clock.elapsed, BreakClock::kTick);
            }
        }
        requests.clear();
    }
}
