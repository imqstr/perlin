#include "client/systems/player/system/bedrock/interaction/BreakStartIntentSystem.hpp"

namespace perlin::interaction {
    void
    requestBreakStart(Query<Read<AttackInput>, Read<AimedBlock>, Without<BreakingBlock, BreakDelay>> ready,
                      Change<StartBreakRequest> requests) {
        for (const auto [actor, attack, aimed] : ready.each()) {
            if (attack.held) {
                requests.put(actor, {.cell = aimed.cell, .face = aimed.face});
            }
        }
    }
}
