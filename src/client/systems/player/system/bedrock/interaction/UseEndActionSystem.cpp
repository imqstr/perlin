#include "client/systems/player/system/bedrock/interaction/UseEndActionSystem.hpp"

namespace perlin::interaction {
    void applyUseEnd(Query<Read<EndUseRequest>, Maybe<UsingItem>> ending, Change<EndUseRequest> requests,
                     Change<UsingItem> users, Change<UseFinished> finished,
                     Change<UseNeedsRelease> needsRelease, Change<RepeatingUse> repeating) {
        for (const auto [actor, reason] : ending.each()) {
            const auto* use = ending.find<UsingItem>(actor);
            if (use && (reason == EndUseRequest::ServerStop || reason == EndUseRequest::Complete)) {
                finished.put(actor, {use->item});
                if (reason == EndUseRequest::ServerStop && use->oncePerPress) {
                    needsRelease.put(actor);
                }
            } else {
                finished.remove(actor);
                needsRelease.remove(actor);
                repeating.remove(actor);
            }
            users.remove(actor);
        }
        requests.clear();
    }
}
