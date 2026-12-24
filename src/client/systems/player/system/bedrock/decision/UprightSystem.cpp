#include "client/systems/player/system/bedrock/decision/UprightSystem.hpp"

namespace perlin::movement {
    void markUpright(
        Query<Read<physics::State>, Without<Gliding, Passenger, SpinAttack, Spectator, Swimming>> walkers,
        Change<Upright> upright) {
        upright.clear();
        for (const auto [actor, state] : walkers.each()) {
            upright.put(actor);
        }
    }
}
