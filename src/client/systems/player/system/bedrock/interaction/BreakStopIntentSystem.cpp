#include "client/systems/player/system/bedrock/interaction/BreakStopIntentSystem.hpp"

namespace perlin::interaction {
    void
    requestBreakStop(Query<Read<AttackInput>, Read<BreakingBlock>, Maybe<AimedBlock, BlockReplaced>> breakers,
                     Change<StopBreakRequest> requests) {
        for (const auto [actor, attack, breaking] : breakers.each()) {
            const auto* aimed = breakers.find<AimedBlock>(actor);
            if (attack.held && breakers.has<BlockReplaced>(actor)) {
                requests.put(actor, StopBreakRequest::Replaced);
            } else if (!attack.held || !aimed || aimed->cell != breaking.cell) {
                requests.put(actor, StopBreakRequest::Abort);
            }
        }
    }
}
