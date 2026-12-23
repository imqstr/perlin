#include "client/systems/player/system/CrawlIntentSystem.hpp"

#include "client/systems/player/component/CrawlRequest.hpp"
#include "client/systems/player/component/Crawling.hpp"
#include "client/systems/player/component/Headroom.hpp"
#include "client/systems/player/component/SwimBlocked.hpp"
#include "client/systems/player/component/Upright.hpp"
#include "world/movement/PlayerPhysics.hpp"

#include <entt/entity/registry.hpp>

namespace perlin::movement {
    void requestCrawling(entt::registry& actors) {
        actors.clear<CrawlRequest>();
        for (const auto [actor, headroom, state] :
             actors.view<const Headroom, const physics::State>().each()) {
            const bool crawling = actors.all_of<Crawling>(actor);
            const bool upright = actors.all_of<Upright>(actor);
            const bool low = headroom == Headroom::Crawling &&
                             (actors.all_of<SwimBlocked>(actor) || (upright && !state.inWater));
            const bool stuck = headroom == Headroom::None && upright && (crawling || state.crawling);
            if ((low || stuck) != crawling) {
                actors.emplace<CrawlRequest>(actor, crawling ? CrawlRequest::Stop : CrawlRequest::Start);
            }
        }
    }
}
