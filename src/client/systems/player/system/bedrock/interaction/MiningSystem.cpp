#include "client/systems/player/system/bedrock/interaction/MiningSystem.hpp"

namespace perlin::interaction {
    void mineBlock(Query<ReadWrite<BreakingBlock>, Read<MiningSpeed>, ReadWrite<BreakClock>> miners,
                   Change<BreakingBlock> breaking, Change<BreakDelay> delays, Change<MiningStep> steps) {
        steps.clear();
        for (const auto [actor, target, speed, clock] : miners.each()) {
            if (clock.elapsed < BreakClock::kTick) {
                continue;
            }
            clock.elapsed -= BreakClock::kTick;
            target.progress += speed.perTick;
            ++target.hits;
            const bool finished = target.progress >= BreakingBlock::kBroken;
            steps.put(actor, {target, finished});
            if (!finished) {
                continue;
            }
            // Blocks that break in one tick chain while the button is held.
            if (target.hits > 1 || speed.instant) {
                delays.put(actor);
            }
            breaking.remove(actor);
        }
    }
}
