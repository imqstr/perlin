#include "client/systems/player/system/bedrock/interaction/ChargedCrossbowSystem.hpp"

namespace perlin::interaction {
    void holdBackChargedCrossbow(Query<Read<UseInput>, Has<CrossbowCharged>> loaded,
                                 Change<CrossbowCharged> charged, Change<UseNeedsRelease> needsRelease) {
        for (const auto [actor, input] : loaded.each()) {
            needsRelease.set(actor, input.held);
        }
        charged.clear();
    }
}
