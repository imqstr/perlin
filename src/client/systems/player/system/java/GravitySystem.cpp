#include "client/systems/player/system/java/GravitySystem.hpp"

namespace perlin::movement {
    namespace {
        void fallToZero(physics::State& state, const JavaTerrain& terrain) {
            // The game truncates here and does not round down.
            if (terrain.cells.CollisionColumnPresent(static_cast<int>(state.x), static_cast<int>(state.z))) {
                state.vy -= .08;
            } else {
                state.vy = state.y > 0 ? -.1 : 0;
            }
        }
    }

    void
    weighJava1201(JavaWalkers<ReadWrite<physics::State>, ReadWrite<Weight>, Maybe<SlowFalling>> walkers) {
        for (const auto [actor, state, weight] : walkers.each()) {
            const bool floats = walkers.has<SlowFalling>(actor) && state.vy <= 0;
            weight.value = floats ? 0.01 : 0.08;
            if (floats) {
                state.fallDistance = 0;
            }
        }
    }

    void levitateJava(JavaWalkers<ReadWrite<physics::State>, Read<Levitation>,
                                  Without<Flying, Gliding, TravelsInLava, TravelsInWater>>
                          walkers) {
        for (const auto [actor, state, levitation] : walkers.each()) {
            state.vy += (0.05 * levitation.level - state.vy) * 0.2;
            state.fallDistance = 0;
        }
    }

    void fallJava189(
        JavaWalkers<ReadWrite<physics::State>, Without<Flying, Gliding, TravelsInLava, TravelsInWater>>
            walkers,
        Shared<JavaTerrain> terrain) {
        for (const auto [actor, state] : walkers.each()) {
            fallToZero(state, *terrain);
        }
    }

    void fallJava1122(JavaWalkers<ReadWrite<physics::State>,
                                  Without<Flying, Gliding, Levitation, TravelsInLava, TravelsInWater>>
                          walkers,
                      Shared<JavaTerrain> terrain) {
        for (const auto [actor, state] : walkers.each()) {
            fallToZero(state, *terrain);
        }
    }

    void fallJava1201(JavaWalkers<ReadWrite<physics::State>, Read<Weight>,
                                  Without<Flying, Gliding, Levitation, TravelsInLava, TravelsInWater>>
                          walkers,
                      Shared<JavaTerrain> terrain) {
        using physics::java189::Floor;
        for (const auto [actor, state, weight] : walkers.each()) {
            if (terrain->cells.CollisionColumnPresent(Floor(state.x), Floor(state.z))) {
                state.vy -= weight.value;
            } else {
                state.vy = state.y > terrain->bottomY ? -0.1 : 0;
            }
        }
    }
}
