#pragma once
#include "client/systems/player/component/Crawling.hpp"
#include "client/systems/player/component/Flying.hpp"
#include "client/systems/player/component/ForcedSneak.hpp"
#include "client/systems/player/component/SneakInput.hpp"
#include "client/systems/player/component/SneakRequest.hpp"
#include "client/systems/player/component/Sneaking.hpp"
#include "util/Ecs.hpp"

namespace perlin::movement {
    using namespace ecs;

    void requestSneaking(Query<Read<SneakInput>, Maybe<Crawling, Flying, ForcedSneak, Sneaking>> actors,
                         Change<SneakRequest> requests);
}
