#pragma once
#include "client/systems/player/component/shared/Crawling.hpp"
#include "client/systems/player/component/shared/Flying.hpp"
#include "client/systems/player/component/bedrock/ForcedSneak.hpp"
#include "client/systems/player/component/shared/SneakInput.hpp"
#include "client/systems/player/component/bedrock/SneakRequest.hpp"
#include "client/systems/player/component/shared/Sneaking.hpp"
#include "util/Ecs.hpp"

namespace perlin::movement {
    using namespace ecs;

    void requestSneaking(Query<Read<SneakInput>, Maybe<Crawling, Flying, ForcedSneak, Sneaking>> actors,
                         Change<SneakRequest> requests);
}
