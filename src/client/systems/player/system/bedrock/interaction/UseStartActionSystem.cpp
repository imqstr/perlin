#include "client/systems/player/system/bedrock/interaction/UseStartActionSystem.hpp"

namespace perlin::interaction {
    void applyUseStart(Query<Read<StartUseRequest>> starting, Change<StartUseRequest> requests,
                       Change<UsingItem> users, Change<UseFinished> finished,
                       Change<UseNeedsRelease> needsRelease, Change<RepeatingUse> repeating) {
        for (const auto [actor, request] : starting.each()) {
            users.put(actor, request.use);
            finished.remove(actor);
            needsRelease.remove(actor);
            repeating.remove(actor);
        }
        requests.clear();
    }
}
