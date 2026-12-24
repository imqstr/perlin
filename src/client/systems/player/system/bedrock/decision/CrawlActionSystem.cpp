#include "client/systems/player/system/bedrock/decision/CrawlActionSystem.hpp"

namespace perlin::movement {
    void applyCrawlRequests(Query<Read<CrawlRequest>> requests, Change<Crawling> crawling) {
        for (const auto [actor, request] : requests.each()) {
            crawling.set(actor, request == CrawlRequest::Start);
        }
    }
}
