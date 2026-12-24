#include "client/systems/player/system/bedrock/decision/GivenSizeSystem.hpp"

namespace perlin::movement {
    void endGivenSize(
        Query<Read<GivenSize>,
              Maybe<CrawlRequest, GlideRequest, RiptideRequest, SneakRequest, SpinEnded, SwimRequest>>
            actors,
        Change<GivenSize> sizes) {
        for (const auto [actor, size] : actors.each()) {
            if (actors.hasAny<CrawlRequest, GlideRequest, RiptideRequest, SneakRequest, SpinEnded,
                              SwimRequest>(actor)) {
                sizes.remove(actor);
            }
        }
    }
}
