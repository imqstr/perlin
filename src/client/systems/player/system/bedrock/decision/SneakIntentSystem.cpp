#include "client/systems/player/system/bedrock/decision/SneakIntentSystem.hpp"

namespace perlin::movement {
    void requestSneaking(Query<Read<SneakInput>, Maybe<Crawling, Flying, ForcedSneak, Sneaking>> actors,
                         Change<SneakRequest> requests) {
        requests.clear();
        for (const auto [actor, key] : actors.each()) {
            const bool sneaks =
                (key.held && !actors.has<Flying>(actor)) || actors.hasAny<Crawling, ForcedSneak>(actor);
            if (sneaks != actors.has<Sneaking>(actor)) {
                requests.put(actor, sneaks ? SneakRequest::Start : SneakRequest::Stop);
            }
        }
    }
}
