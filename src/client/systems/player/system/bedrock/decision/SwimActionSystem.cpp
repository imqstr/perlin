#include "client/systems/player/system/bedrock/decision/SwimActionSystem.hpp"

namespace perlin::movement {
    void applySwimRequests(Query<Read<SwimRequest>> requests, Change<Swimming> swimming) {
        for (const auto [actor, request] : requests.each()) {
            swimming.set(actor, request == SwimRequest::Start);
        }
    }
}
