#include "client/systems/player/system/CrawlActionSystem.hpp"

#include "client/systems/player/component/CrawlRequest.hpp"
#include "client/systems/player/component/Crawling.hpp"
#include "client/systems/player/component/SetFlag.hpp"

namespace perlin::movement {
    void applyCrawlRequests(entt::registry& actors) {
        for (const auto [actor, request] : actors.view<const CrawlRequest>().each()) {
            setFlag<Crawling>(actors, actor, request == CrawlRequest::Start);
        }
    }
}
