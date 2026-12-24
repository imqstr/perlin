#include "client/systems/player/system/java/LavaSystem.hpp"

#include "world/movement/java/1.20.1/Physics.hpp"

namespace perlin::movement {
    namespace {
        using namespace physics::java189;

        bool touchesLava(const physics::World& blocks, const physics::Box& body) {
            constexpr double vertical = .4f, horizontal = .1f;
            const physics::Box hot{body.x0 + horizontal, body.y0 + vertical, body.z0 + horizontal,
                                   body.x1 - horizontal, body.y1 - vertical, body.z1 - horizontal};
            for (int x = Floor(hot.x0); x < Floor(hot.x1 + 1); ++x) {
                for (int y = Floor(hot.y0); y < Floor(hot.y1 + 1); ++y) {
                    for (int z = Floor(hot.z0); z < Floor(hot.z1 + 1); ++z) {
                        if (blocks.Query(x, y, z).fluid == 2) {
                            return true;
                        }
                    }
                }
            }
            return false;
        }
    }

    void senseJava189Lava(JavaWalkers<ReadWrite<physics::State>, Maybe<Flying, TravelsInWater>> walkers,
                          Shared<JavaTerrain> terrain, Change<TravelsInLava> travels) {
        travels.clear();
        for (const auto [actor, state] : walkers.each()) {
            state.inLava = touchesLava(terrain->cells, Body(state));
            travels.set(actor, state.inLava && !walkers.hasAny<Flying, TravelsInWater>(actor));
        }
    }

    void senseJava1201Lava(
        JavaWalkers<ReadWrite<physics::State>, ReadWrite<FluidDepth>, Maybe<Flying, TravelsInWater>> walkers,
        Shared<JavaTerrain> terrain, Change<TravelsInLava> travels) {
        travels.clear();
        const double strength = terrain->ultraWarm ? 0.007 : 0.0023333333333333335;
        for (const auto [actor, state, depth] : walkers.each()) {
            depth.lava = 0;
            if (!walkers.has<Flying>(actor)) {
                const auto lava = physics::java1201::TouchFluid(terrain->cells, Body(state), 2, strength,
                                                                state.vx, state.vz);
                if (lava.touched) {
                    state.vx += lava.push.x;
                    state.vy += lava.push.y;
                    state.vz += lava.push.z;
                }
                depth.lava = lava.depth;
            }
            state.inLava = depth.lava > 0;
            travels.set(actor, state.inLava && !walkers.has<TravelsInWater>(actor));
        }
    }
}
