#include "client/systems/player/system/bedrock/decision/CrawlIntentSystem.hpp"

namespace perlin::movement {
    void requestCrawling(
        Query<Read<Headroom>, Read<physics::State>, Maybe<Crawling, SwimBlocked, TouchesWater, Upright>>
            actors,
        Change<CrawlRequest> requests) {
        requests.clear();
        for (const auto [actor, headroom, state] : actors.each()) {
            const bool crawling = actors.has<Crawling>(actor);
            const bool upright = actors.has<Upright>(actor);
            const bool low =
                headroom == Headroom::Crawling &&
                (actors.has<SwimBlocked>(actor) || (upright && !actors.has<TouchesWater>(actor)));
            const bool stuck = headroom == Headroom::None && upright && (crawling || state.crawling);
            if ((low || stuck) != crawling) {
                requests.put(actor, crawling ? CrawlRequest::Stop : CrawlRequest::Start);
            }
        }
    }
}
