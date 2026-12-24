#include "client/systems/player/system/bedrock/travel/FootingSystem.hpp"

#include <cmath>

namespace perlin::movement {
    void feelGround(Query<Read<physics::State>, Has<Travelling>> actors, Shared<Terrain> terrain,
                    Change<Footing> footing) {
        for (const auto [actor, state] : actors.each()) {
            if (!state.onGround) {
                footing.put(actor);
                continue;
            }
            const auto under =
                terrain->blocks->Query(static_cast<int>(std::floor(state.x)),
                                       static_cast<int>(std::floor(static_cast<float>(state.y) + -0.1f)),
                                       static_cast<int>(std::floor(state.z)));
            const bool slippery = under.Empty() && !under.fluid && under.friction <= 0;
            footing.put(actor,
                        {.friction = slippery ? 0.6f : under.friction, .soulSand = under.surface == 4});
        }
    }
}
