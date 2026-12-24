#pragma once
#include "client/systems/player/component/bedrock/CrawlRequest.hpp"
#include "client/systems/player/component/shared/Crawling.hpp"
#include "client/systems/player/component/bedrock/Headroom.hpp"
#include "client/systems/player/component/bedrock/SwimBlocked.hpp"
#include "client/systems/player/component/bedrock/TouchesWater.hpp"
#include "client/systems/player/component/bedrock/Upright.hpp"
#include "util/Ecs.hpp"
#include "world/movement/PlayerPhysics.hpp"

namespace perlin::movement {
    using namespace ecs;

    void requestCrawling(
        Query<Read<Headroom>, Read<physics::State>, Maybe<Crawling, SwimBlocked, TouchesWater, Upright>>
            actors,
        Change<CrawlRequest> requests);
}
