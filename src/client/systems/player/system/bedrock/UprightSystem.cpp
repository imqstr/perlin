#include "client/systems/player/system/bedrock/UprightSystem.hpp"

namespace perlin::movement {
    void markUpright(Query<Read<physics::State>, Without<Flying, Gliding, Passenger, Swimming>> walkers,
                     Change<Upright> upright) {
        upright.clear();
        for (const auto [actor, state] : walkers.each()) {
            if (!state.spinAttack) {
                upright.put(actor);
            }
        }
    }
}
