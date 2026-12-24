#pragma once
#include "client/systems/player/component/bedrock/CrawlRequest.hpp"
#include "client/systems/player/component/bedrock/GivenSize.hpp"
#include "client/systems/player/component/bedrock/RiptideRequest.hpp"
#include "client/systems/player/component/bedrock/SneakRequest.hpp"
#include "client/systems/player/component/bedrock/SpinAttack.hpp"
#include "client/systems/player/component/bedrock/SwimRequest.hpp"
#include "client/systems/player/component/shared/GlideRequest.hpp"
#include "util/Ecs.hpp"

namespace perlin::movement {
    using namespace ecs;

    void endGivenSize(
        Query<Read<GivenSize>,
              Maybe<CrawlRequest, GlideRequest, RiptideRequest, SneakRequest, SpinEnded, SwimRequest>>
            actors,
        Change<GivenSize> sizes);
}
