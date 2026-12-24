#include "client/systems/player/system/java/BlockEscapeSystem.hpp"

#include "world/movement/java/1.20.1/Physics.hpp"

namespace perlin::movement {
    namespace {
        using namespace physics::java189;
        using physics::java1201::kShapeEpsilon;

        // Checks the four corners of the body in the order of the game. The last push along an axis wins.
        template <class Closed> void escape(physics::State& state, double speed, Closed closed) {
            struct Side {
                int dx, dz;
                double distance;
            };
            constexpr double radius = double(0.6f) * 0.35;
            constexpr double corners[][2]{
                {-radius, radius}, {-radius, -radius}, {radius, -radius}, {radius, radius}};
            for (const auto& [offsetX, offsetZ] : corners) {
                const double px = state.x + offsetX, pz = state.z + offsetZ;
                const int x = Floor(px), z = Floor(pz);
                if (!closed(x, z)) {
                    continue;
                }
                const double fx = px - x, fz = pz - z;
                const Side sides[]{{-1, 0, fx}, {1, 0, 1 - fx}, {0, -1, fz}, {0, 1, 1 - fz}};
                const Side* nearest = nullptr;
                for (const Side& side : sides) {
                    const bool nearer = !nearest || side.distance < nearest->distance;
                    if (nearer && !closed(x + side.dx, z + side.dz)) {
                        nearest = &side;
                    }
                }
                if (!nearest) {
                    continue;
                }
                if (nearest->dx != 0) {
                    state.vx = speed * nearest->dx;
                } else {
                    state.vz = speed * nearest->dz;
                }
            }
        }

        bool suffocates(const physics::World& world, const physics::Box& body, int x, int z) {
            if (!world.CollisionColumnPresent(x, z)) {
                return false;
            }
            const double bottom = body.y0 + kShapeEpsilon, top = body.y1 - kShapeEpsilon;
            for (int y = Floor(bottom); y <= Floor(top); ++y) {
                const auto block = world.CollisionQuery(x, y, z);
                if (!block.javaSuffocates) {
                    continue;
                }
                for (const auto& box : block.boxes) {
                    if (y + box.y1 > bottom && y + box.y0 < top) {
                        return true;
                    }
                }
            }
            return false;
        }
    }

    void escapeJava189Blocks(JavaWalkers<ReadWrite<physics::State>, Without<Spectator>> walkers,
                             Shared<JavaTerrain> terrain) {
        for (const auto [actor, state] : walkers.each()) {
            const int y = Floor(Body(state).y0 + .5);
            escape(state, 0.1f, [&](int x, int z) {
                return terrain->cells.Query(x, y, z).javaNormalCube ||
                       terrain->cells.Query(x, y + 1, z).javaNormalCube;
            });
        }
    }

    void escapeJava1201Blocks(JavaWalkers<ReadWrite<physics::State>, Read<SneakInput>, Read<ArmorPerks>,
                                          ReadWrite<BorderSide>, Without<Spectator>>
                                  walkers,
                              Shared<JavaTerrain> terrain) {
        for (const auto [actor, state, sneak, armor, side] : walkers.each()) {
            const auto around = terrain->around(state, side);
            const physics::java1201::PlayerWorld world(around, state, sneak.held, armor.leatherBoots);
            const auto body = Body(state);
            escape(state, 0.1, [&](int x, int z) {
                return suffocates(world, body, x, z);
            });
        }
    }
}
