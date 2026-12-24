#include "client/systems/player/system/java/LandingSystem.hpp"

#include "world/movement/java/1.20.1/Physics.hpp"

#include <cmath>

namespace perlin::movement {
    namespace {
        constexpr uint8_t kSlime = 1, kBed = 2;

        physics::BlockShape floorOf(const physics::State& state, const JavaTerrain& terrain) {
            using physics::java189::Floor;
            const int x = Floor(state.x), y = Floor(state.y - double(.2f)), z = Floor(state.z);
            auto floor = terrain.cells.Query(x, y, z);
            if (floor.isAir) {
                auto below = terrain.cells.Query(x, y - 1, z);
                if (below.javaFenceSupport) {
                    return below;
                }
            }
            return floor;
        }

        // Flying, gliding and swimming ignore the sneak key here.
        template <class Walkers>
        bool stepsCarefully(const Walkers& walkers, entt::entity actor, const SneakInput& sneak) {
            return sneak.held && !walkers.template hasAny<Flying, Gliding, TravelsInWater>(actor);
        }

        void slowOnSlime(physics::State& state) {
            if (state.onGround && std::abs(state.vy) < 0.1) {
                const double factor = 0.4 + std::abs(state.vy) * 0.2;
                state.vx *= factor;
                state.vz *= factor;
            }
        }
    }

    void landJava189(JavaWalkers<ReadWrite<physics::State>, Read<SneakInput>, Without<Spectator>> walkers,
                     Shared<JavaTerrain> terrain) {
        for (const auto [actor, state, sneak] : walkers.each()) {
            if (!state.verticalCollision) {
                continue;
            }
            const auto floor = floorOf(state, *terrain);
            const bool bounces = !sneak.held && state.vy < 0;
            if (floor.surface == kSlime && bounces) {
                state.vy = -state.vy;
            } else if (floor.javaBedBounce && bounces) {
                state.vy = -state.vy * double(.66f);
            } else if (floor.surface != kSlime || sneak.held) {
                state.vy = 0;
            }
        }
    }

    void landJava1201(JavaWalkers<ReadWrite<physics::State>, Read<SneakInput>, Without<Spectator>,
                                  Maybe<Flying, Gliding, TravelsInWater>>
                          walkers,
                      Shared<JavaTerrain> terrain) {
        for (const auto [actor, state, sneak] : walkers.each()) {
            if (!state.verticalCollision) {
                continue;
            }
            const auto floor = physics::java1201::Support(state, terrain->cells);
            const bool bounces = !stepsCarefully(walkers, actor, sneak) && state.vy < 0;
            if (floor.surface == kSlime && bounces) {
                state.vy = -state.vy;
            } else if (floor.surface == kBed && bounces) {
                state.vy = -state.vy * 0.66f;
            } else {
                state.vy = 0;
            }
        }
    }

    void slowOnJava189Slime(JavaWalkers<ReadWrite<physics::State>, Read<SneakInput>, Without<Flying>> walkers,
                            Shared<JavaTerrain> terrain) {
        for (const auto [actor, state, sneak] : walkers.each()) {
            if (!sneak.held && floorOf(state, *terrain).surface == kSlime) {
                slowOnSlime(state);
            }
        }
    }

    void slowOnJava1201Slime(JavaWalkers<ReadWrite<physics::State>, Read<SneakInput>, Without<Spectator>,
                                         Maybe<Flying, Gliding, TravelsInWater>>
                                 walkers,
                             Shared<JavaTerrain> terrain) {
        for (const auto [actor, state, sneak] : walkers.each()) {
            if (!stepsCarefully(walkers, actor, sneak) &&
                physics::java1201::Support(state, terrain->cells).surface == kSlime) {
                slowOnSlime(state);
            }
        }
    }
}
