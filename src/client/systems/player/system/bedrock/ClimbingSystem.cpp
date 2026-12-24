#include "client/systems/player/system/bedrock/ClimbingSystem.hpp"

#include <cmath>

namespace perlin::movement {
    void senseClimbing(Query<Read<physics::State>, Read<physics::Input>> actors, Shared<Terrain> terrain,
                       Change<Climbing> climbing) {
        for (const auto [actor, state, input] : actors.each()) {
            const auto feet =
                terrain->blocks->Query(static_cast<int>(std::floor(state.x)),
                                       static_cast<int>(std::floor(static_cast<float>(state.y))),
                                       static_cast<int>(std::floor(state.z)));
            const bool ladder = feet.climbable || (feet.powderSnow && input.canStandOnPowderSnow);
            climbing.set(actor, input.wallClimbing || (input.canClimb && ladder));
        }
    }
}
