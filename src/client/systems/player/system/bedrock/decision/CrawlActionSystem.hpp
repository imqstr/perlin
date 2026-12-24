#pragma once
#include "client/systems/player/component/bedrock/CrawlRequest.hpp"
#include "client/systems/player/component/shared/Crawling.hpp"
#include "util/Ecs.hpp"

namespace perlin::movement {
    using namespace ecs;

    void applyCrawlRequests(Query<Read<CrawlRequest>> requests, Change<Crawling> crawling);
}
