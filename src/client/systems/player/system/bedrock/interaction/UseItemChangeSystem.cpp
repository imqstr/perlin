#include "client/systems/player/system/bedrock/interaction/UseItemChangeSystem.hpp"

namespace perlin::interaction {
    void cancelChangedUse(Query<Read<HeldItem>, Read<UsingItem>> users,
                          Query<Read<HeldItem>, Read<UseFinished>> finished, Query<Read<HeldItem>> holders,
                          Change<EndUseRequest> requests, Change<RepeatingUse> repeating) {
        for (const auto [actor, held, use] : users.each()) {
            if (!held.continues(use.item)) {
                requests.put(actor, EndUseRequest::Cancel);
            }
        }
        for (const auto [actor, held, last] : finished.each()) {
            if (!held.continues(last.item)) {
                requests.put(actor, EndUseRequest::Cancel);
            }
        }
        for (const auto [actor, held] : holders.each()) {
            if (held.empty()) {
                repeating.remove(actor);
            }
        }
    }
}
