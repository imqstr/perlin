#pragma once
#include "client/systems/player/component/CrawlRequest.hpp"
#include "client/systems/player/component/Crawling.hpp"
#include "client/systems/player/component/Headroom.hpp"
#include "client/systems/player/component/SwimBlocked.hpp"
#include "client/systems/player/component/Upright.hpp"
#include "util/Ecs.hpp"
#include "world/movement/PlayerPhysics.hpp"

namespace perlin::movement {
    using namespace ecs;

    void
    requestCrawling(Query<Read<Headroom>, Read<physics::State>, Maybe<Crawling, SwimBlocked, Upright>> actors,
                    Change<CrawlRequest> requests);
}
