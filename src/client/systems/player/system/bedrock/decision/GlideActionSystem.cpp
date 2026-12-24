#include "client/systems/player/system/bedrock/decision/GlideActionSystem.hpp"

namespace perlin::movement {
    void applyGlideRequests(Query<Read<GlideRequest>> requests, Change<Gliding> gliding) {
        for (const auto [actor, request] : requests.each()) {
            gliding.set(actor, request == GlideRequest::Start);
        }
    }
}
