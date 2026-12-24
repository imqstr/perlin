#include "client/systems/player/system/bedrock/decision/SneakSpeedSystem.hpp"

#include <algorithm>
#include <cmath>

namespace perlin::movement {
    void updateSneakSpeed(Query<ReadWrite<SneakSpeed>, Maybe<Sneaking>> actors) {
        for (const auto [actor, speed] : actors.each()) {
            const int level = actors.has<Sneaking>(actor) ? std::max(speed.swiftSneak, 0) : 0;
            speed.scale = std::fmin(static_cast<float>(level) * 0.15f + 0.3f, 1.0f);
        }
    }
}
