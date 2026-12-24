#include "client/systems/player/system/java/WalkDistanceSystem.hpp"

#include <cmath>

namespace perlin::movement {
    void measureJava1122Walk(
        JavaWalkers<Read<physics::State>, Read<Stride>, Read<SneakInput>, ReadWrite<WalkDistance>> walkers) {
        for (const auto [actor, state, stride, sneak, distance] : walkers.each()) {
            distance.previous = distance.total;
            if (!(sneak.held && state.onGround)) {
                distance.total +=
                    static_cast<float>(std::hypot(state.x - stride.from.x, state.z - stride.from.z) * 0.6);
            }
        }
    }

    void measureJava1201Walk(JavaWalkers<Read<Stride>, ReadWrite<WalkDistance>, Maybe<Spectator>> walkers) {
        for (const auto [actor, stride, distance] : walkers.each()) {
            distance.previous = distance.total;
            if (!walkers.has<Spectator>(actor)) {
                const double x = stride.done.x, z = stride.done.z;
                distance.total += static_cast<float>(std::sqrt(x * x + z * z)) * 0.6f;
            }
        }
    }
}
