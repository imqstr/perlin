#include "client/systems/player/system/java/DragSystem.hpp"

#include <cmath>

namespace perlin::movement {
    namespace {
        void slowSideways(physics::State& state, double left) {
            state.vx *= left;
            state.vz *= left;
        }

        // A sprinting swimmer keeps the height.
        void sink(physics::State& state, const Stride& stride, const Weight& weight, bool sprints) {
            if (sprints) {
                return;
            }
            const bool falling = stride.wanted.y <= 0;
            const double next = state.vy - weight.value / 16.0;
            if (falling && std::abs(state.vy - 0.005) >= 0.003 && std::abs(next) < 0.003) {
                state.vy = -0.003;
            } else {
                state.vy = next;
            }
        }
    }

    void slowJavaWalk(JavaWalkers<ReadWrite<physics::State>, Read<TravelDrag>,
                                  Without<Flying, Gliding, TravelsInLava, TravelsInWater>>
                          walkers) {
        for (const auto [actor, state, drag] : walkers.each()) {
            state.vy *= .98f;
            slowSideways(state, drag.horizontal);
        }
    }

    void slowJavaFlight(
        JavaWalkers<ReadWrite<physics::State>, Read<TravelDrag>, Read<FlightClimb>, Has<Flying>> flyers) {
        for (const auto [actor, state, drag, climb] : flyers.each()) {
            state.vy = climb.speed * 0.6;
            slowSideways(state, drag.horizontal);
            state.fallDistance = 0;
        }
    }

    void slowInJava189Water(
        JavaWalkers<ReadWrite<physics::State>, Read<TravelDrag>, Has<TravelsInWater>> swimmers) {
        for (const auto [actor, state, drag] : swimmers.each()) {
            slowSideways(state, drag.horizontal);
            state.vy *= static_cast<double>(0.8f);
            state.vy -= 0.02;
        }
    }

    void slowInJava189Lava(JavaWalkers<ReadWrite<physics::State>, Has<TravelsInLava>> swimmers) {
        for (const auto [actor, state] : swimmers.each()) {
            slowSideways(state, 0.5);
            state.vy *= 0.5;
            state.vy -= 0.02;
        }
    }

    void slowInJava1201Water(JavaWalkers<ReadWrite<physics::State>, Read<Stride>, Read<TravelDrag>,
                                         Read<Weight>, Has<TravelsInWater>, Maybe<Sprinting>>
                                 swimmers) {
        for (const auto [actor, state, stride, drag, weight] : swimmers.each()) {
            slowSideways(state, drag.horizontal);
            if (state.horizontalCollision && state.onClimbable) {
                state.vy = 0.2;
            }
            state.vy *= 0.8f;
            sink(state, stride, weight, swimmers.has<Sprinting>(actor));
        }
    }

    void slowInJava1201Lava(JavaWalkers<ReadWrite<physics::State>, Read<Stride>, Read<FluidDepth>,
                                        Read<Weight>, Has<TravelsInLava>, Maybe<Sprinting>>
                                swimmers) {
        for (const auto [actor, state, stride, depth, weight] : swimmers.each()) {
            slowSideways(state, 0.5);
            if (depth.lava <= 0.4) {
                state.vy *= 0.8f;
                sink(state, stride, weight, swimmers.has<Sprinting>(actor));
            } else {
                state.vy *= 0.5;
            }
            state.vy -= weight.value / 4.0;
        }
    }
}
