#include "client/systems/player/system/bedrock/interaction/UseReleaseSystem.hpp"

namespace perlin::interaction {
    void requestUseRelease(Query<Read<UseInput>, Read<UsingItem>> users, Change<EndUseRequest> requests) {
        for (const auto [actor, input, use] : users.each()) {
            if (!input.held) {
                requests.put(actor, EndUseRequest::Release);
            }
        }
    }
}
