#include "client/systems/player/system/bedrock/decision/OpenAboveSystem.hpp"

#include <cmath>

namespace perlin::movement {
    namespace {
        int centre(double low, double high) {
            const float half = (static_cast<float>(high) - static_cast<float>(low)) * 0.5f;
            return static_cast<int>(std::floor(half + static_cast<float>(low)));
        }
    }

    void senseOpenAbove(Query<Read<physics::State>, Maybe<Sneaking>> actors, Shared<Terrain> terrain,
                        Change<OpenAbove> openAbove) {
        for (const auto [actor, state] : actors.each()) {
            const auto box = physics::BoundingBox(state, actors.has<Sneaking>(actor));
            const auto above = terrain->blocks->Query(centre(box.x0, box.x1), centre(box.y0, box.y1) + 1,
                                                      centre(box.z0, box.z1));
            openAbove.set(actor, above.isAir && above.fluid == 0 && above.Empty());
        }
    }
}
