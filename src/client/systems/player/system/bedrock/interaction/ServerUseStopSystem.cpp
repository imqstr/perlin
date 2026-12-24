#include "client/systems/player/system/bedrock/interaction/ServerUseStopSystem.hpp"

namespace perlin::interaction {
    void requestServerUseStop(Query<Read<UsingItem>, Has<ServerStoppedUse>, Without<EndUseRequest>> stopped,
                              Change<ServerStoppedUse> reports, Change<EndUseRequest> requests) {
        for (const auto [actor, use] : stopped.each()) {
            requests.put(actor, EndUseRequest::ServerStop);
        }
        reports.clear();
    }
}
