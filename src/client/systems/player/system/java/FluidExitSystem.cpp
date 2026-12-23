#include "client/systems/player/system/java/FluidExitSystem.hpp"

#include "world/movement/java/1.20.1/Physics.hpp"

#include <cmath>

namespace perlin::movement {
    namespace {
        using namespace physics::java189;

        physics::Box shoreAbove(const physics::State& state, const Stride& stride) {
            const double rise = state.vy + 0.6f - state.y + stride.from.y;
            return Offset(Body(state), state.vx, rise, state.vz);
        }

        bool hasFluid(const physics::World& blocks, int x0, int x1, int y0, int y1, int z0, int z1) {
            for (int x = x0; x <= x1; ++x) {
                for (int y = y0; y <= y1; ++y) {
                    for (int z = z0; z <= z1; ++z) {
                        if (blocks.Query(x, y, z).fluid) {
                            return true;
                        }
                    }
                }
            }
            return false;
        }

        // The last cell before an edge. A body that ends at the edge does not reach the next one.
        int lastCell(double edge) {
            return static_cast<int>(std::ceil(edge)) - 1;
        }
    }

    void leaveJava189Fluid(JavaWalkers<ReadWrite<physics::State>, Read<Stride>, ReadWrite<BorderSide>,
                                       Maybe<TravelsInLava, TravelsInWater>>
                               swimmers,
                           Shared<JavaTerrain> terrain) {
        for (const auto [actor, state, stride, side] : swimmers.each()) {
            if (!state.horizontalCollision || !swimmers.hasAny<TravelsInLava, TravelsInWater>(actor)) {
                continue;
            }
            const auto shore = shoreAbove(state, stride);
            if (!AnyCollision(terrain->around(state, side), shore) &&
                !hasFluid(terrain->cells, Floor(shore.x0), Floor(shore.x1), Floor(shore.y0), Floor(shore.y1),
                          Floor(shore.z0), Floor(shore.z1))) {
                state.vy = .3f;
            }
        }
    }

    void leaveJava1201Fluid(
        JavaWalkers<ReadWrite<physics::State>, Read<Stride>, Read<SneakInput>, Read<ArmorPerks>,
                    ReadWrite<BorderSide>, Maybe<TravelsInLava, TravelsInWater>>
            swimmers,
        Shared<JavaTerrain> terrain) {
        for (const auto [actor, state, stride, sneak, armor, side] : swimmers.each()) {
            if (!state.horizontalCollision || !swimmers.hasAny<TravelsInLava, TravelsInWater>(actor)) {
                continue;
            }
            const auto shore = shoreAbove(state, stride);
            const auto around = terrain->around(state, side);
            const physics::java1201::PlayerWorld world(around, state, sneak.held, armor.leatherBoots);
            if (!physics::java1201::Blocked(world, shore) &&
                !hasFluid(terrain->cells, Floor(shore.x0), lastCell(shore.x1), Floor(shore.y0),
                          lastCell(shore.y1), Floor(shore.z0), lastCell(shore.z1))) {
                state.vy = 0.3f;
            }
        }
    }
}
