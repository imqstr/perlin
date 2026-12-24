#include "client/systems/player/system/bedrock/interaction/BreakStopActionSystem.hpp"

namespace perlin::interaction {
    void applyBreakStop(Query<Read<StopBreakRequest>, ReadWrite<BreakClock>> stopping,
                        Change<StopBreakRequest> requests, Change<BreakingBlock> breaking,
                        Change<BreakDelay> delays) {
        for (const auto [actor, reason, clock] : stopping.each()) {
            breaking.remove(actor);
            if (reason == StopBreakRequest::Replaced) {
                clock.elapsed = 0.0;
                delays.put(actor);
            }
        }
        requests.clear();
    }
}
