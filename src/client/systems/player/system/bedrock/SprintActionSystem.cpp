#include "client/systems/player/system/bedrock/SprintActionSystem.hpp"

namespace perlin::movement {
    void applySprintRequests(Query<Read<SprintRequest>> requests, Change<Sprinting> sprinting) {
        for (const auto [actor, request] : requests.each()) {
            sprinting.set(actor, request == SprintRequest::Start);
        }
    }
}
