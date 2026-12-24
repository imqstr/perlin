#include "client/systems/player/system/bedrock/decision/SneakActionSystem.hpp"

namespace perlin::movement {
    void applySneakRequests(Query<Read<SneakRequest>> requests, Change<Sneaking> sneaking) {
        for (const auto [actor, request] : requests.each()) {
            sneaking.set(actor, request == SneakRequest::Start);
        }
    }
}
