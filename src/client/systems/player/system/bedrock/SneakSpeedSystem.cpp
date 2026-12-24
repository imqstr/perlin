#include "client/systems/player/system/bedrock/SneakSpeedSystem.hpp"
#include "world/movement/PlayerPhysics.hpp"

namespace perlin::movement {
    void updateSneakSpeed(Query<ReadWrite<SneakSpeed>, Maybe<Sneaking>> actors) {
        for (const auto [actor, speed] : actors.each()) {
            speed.scale = physics::SneakSpeed(speed.swiftSneak, actors.has<Sneaking>(actor));
        }
    }
}
