#include "client/systems/player/system/bedrock/interaction/UseCompletionSystem.hpp"

namespace perlin::interaction {
    void requestUseCompletion(Query<Read<UsingItem>, Read<UseClock>, Without<EndUseRequest>> users,
                              Change<EndUseRequest> requests) {
        for (const auto [actor, use, clock] : users.each()) {
            if (use.complete(clock.tick)) {
                requests.put(actor, EndUseRequest::Complete);
            }
        }
    }
}
