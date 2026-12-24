#include "client/systems/player/system/java/CollisionSystem.hpp"

#include "world/movement/java/1.20.1/Physics.hpp"

#include <array>
#include <cmath>
#include <vector>

namespace perlin::movement {
    namespace {
        using namespace physics::java189;
        using physics::Box;
        using physics::java1201::Sweep;
        using physics::java1201::SweepResult;

        void centre(physics::State& state) {
            state.x = (state.box.x0 + state.box.x1) * .5;
            state.y = state.box.y0;
            state.z = (state.box.z0 + state.box.z1) * .5;
        }

        void touch(physics::State& state, bool x, bool vertical, bool z, bool down) {
            state.horizontalCollisionX = x;
            state.horizontalCollisionZ = z;
            state.horizontalCollision = x || z;
            state.verticalCollision = vertical;
            state.collision = state.horizontalCollision || vertical;
            state.onGround = vertical && down;
        }

        template <class Move> double horizontalSquared(const Move& move) {
            return move.x * move.x + move.z * move.z;
        }

        // Rises as far as the blocks above the body, or above its whole path, allow.
        Travel climb(Box body, double x, double z, const std::vector<Box>& boxes, bool wholePath) {
            double up = kStep;
            const Box head = wholePath ? Expand(body, x, 0, z) : body;
            for (const auto& box : boxes) {
                up = Clip(box, head, up, 1);
            }
            body = Offset(body, 0, up, 0);
            for (const auto& box : boxes) {
                x = Clip(box, body, x, 0);
            }
            body = Offset(body, x, 0, 0);
            for (const auto& box : boxes) {
                z = Clip(box, body, z, 2);
            }
            body = Offset(body, 0, 0, z);
            double down = -up;
            for (const auto& box : boxes) {
                down = Clip(box, body, down, 1);
            }
            return {Offset(body, 0, down, 0), x, down, z};
        }

        SweepResult climb(const physics::World& world, const Box& body, const glm::dvec3& wanted,
                          const SweepResult& flat) {
            auto step = Sweep(world, body, wanted.x, kStep, wanted.z);
            const double rise = Sweep(world, body.Expand(wanted.x, 0, wanted.z), 0, kStep, 0).y;
            if (rise < kStep) {
                auto partial = Sweep(world, body.Offset(0, rise, 0), wanted.x, 0, wanted.z);
                partial.y = rise;
                if (horizontalSquared(partial) > horizontalSquared(step)) {
                    step = partial;
                }
            }
            if (horizontalSquared(step) <= horizontalSquared(flat)) {
                return flat;
            }
            const auto descent = Sweep(world, step.box, 0, wanted.y - step.y, 0);
            step.y += descent.y;
            step.box = descent.box;
            return step;
        }
    }

    void collideJava189(
        JavaWalkers<ReadWrite<physics::State>, ReadWrite<Stride>, ReadWrite<BorderSide>, Without<Spectator>>
            walkers,
        Shared<JavaTerrain> terrain) {
        for (const auto [actor, state, stride, side] : walkers.each()) {
            const auto world = terrain->around(state, side);
            const Box body = Body(state);
            const auto [x, y, z] = std::array{stride.wanted.x, stride.wanted.y, stride.wanted.z};
            Travel moved = Slide(body, x, y, z, Collision(world, Expand(body, x, y, z)));
            const bool canStep = state.onGround || (y < 0 && moved.y != y);
            if (canStep && (moved.x != x || moved.z != z)) {
                const auto boxes = Collision(world, Expand(body, x, kStep, z));
                const auto over = climb(body, x, z, boxes, true), up = climb(body, x, z, boxes, false);
                const auto& best = horizontalSquared(over) > horizontalSquared(up) ? over : up;
                if (horizontalSquared(best) > horizontalSquared(moved)) {
                    moved = best;
                }
            }
            state.box = moved.box;
            state.hasBox = true;
            centre(state);
            stride.done = {moved.x, moved.y, moved.z};
            touch(state, x != moved.x, y != moved.y, z != moved.z, y < 0);
        }
    }

    void collideJava1201(JavaWalkers<ReadWrite<physics::State>, Read<SneakInput>, Read<ArmorPerks>,
                                     ReadWrite<Stride>, ReadWrite<BorderSide>, Without<Spectator>>
                             walkers,
                         Shared<JavaTerrain> terrain) {
        for (const auto [actor, state, sneak, armor, stride, side] : walkers.each()) {
            const auto around = terrain->around(state, side);
            const physics::java1201::PlayerWorld world(around, state, sneak.held, armor.leatherBoots);
            const Box body = Body(state);
            const glm::dvec3 wanted = stride.wanted;
            auto moved = Sweep(world, body, wanted.x, wanted.y, wanted.z);
            const bool canStep = state.onGround || (wanted.y < 0 && wanted.y != moved.y);
            if (canStep && (moved.x != wanted.x || moved.z != wanted.z)) {
                moved = climb(world, body, wanted, moved);
            }
            if (horizontalSquared(moved) + moved.y * moved.y > 1e-7) {
                state.x += moved.x;
                state.y += moved.y;
                state.z += moved.z;
                state.hasBox = false;
                state.box = Body(state);
                state.hasBox = true;
            }
            stride.done = {moved.x, moved.y, moved.z};
            touch(state, std::abs(wanted.x - moved.x) >= 1e-5f, wanted.y != moved.y,
                  std::abs(wanted.z - moved.z) >= 1e-5f, wanted.y < 0);
        }
    }

    void liftJava189Spectator(JavaWalkers<ReadWrite<physics::State>, Has<Spectator>> spectators) {
        for (const auto [actor, state] : spectators.each()) {
            state.onGround = false;
        }
    }

    void
    moveJava189Spectator(JavaWalkers<ReadWrite<physics::State>, Read<Stride>, Has<Spectator>> spectators) {
        for (const auto [actor, state, stride] : spectators.each()) {
            state.box = Offset(Body(state), stride.wanted.x, stride.wanted.y, stride.wanted.z);
            state.hasBox = true;
            centre(state);
        }
    }

    void
    moveJava1201Spectator(JavaWalkers<ReadWrite<physics::State>, Read<Stride>, Has<Spectator>> spectators) {
        for (const auto [actor, state, stride] : spectators.each()) {
            state.x += stride.wanted.x;
            state.y += stride.wanted.y;
            state.z += stride.wanted.z;
            state.hasBox = false;
            touch(state, false, false, false, false);
        }
    }

    void countJavaFall(JavaWalkers<ReadWrite<physics::State>, Read<Stride>, Without<Spectator>> walkers) {
        for (const auto [actor, state, stride] : walkers.each()) {
            if (state.onGround) {
                state.fallDistance = 0;
            } else if (stride.done.y < 0) {
                state.fallDistance = static_cast<float>(state.fallDistance - stride.done.y);
            }
        }
    }

    void stopAtJavaWalls(JavaWalkers<ReadWrite<physics::State>, Without<Spectator>> walkers) {
        for (const auto [actor, state] : walkers.each()) {
            if (state.horizontalCollisionX) {
                state.vx = 0;
            }
            if (state.horizontalCollisionZ) {
                state.vz = 0;
            }
        }
    }
}
