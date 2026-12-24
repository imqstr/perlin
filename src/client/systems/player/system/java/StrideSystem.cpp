#include "client/systems/player/system/java/StrideSystem.hpp"

#include "world/movement/java/1.20.1/Physics.hpp"

#include <cmath>

namespace perlin::movement {
    namespace {
        using namespace physics::java189;

        void dropDrift(physics::State& state, double limit) {
            for (double* speed : {&state.vx, &state.vy, &state.vz}) {
                if (std::abs(*speed) < limit) {
                    *speed = 0;
                }
            }
        }

        template <class Supported> void stopAtEdge(Stride& stride, Supported supported) {
            constexpr double step = 0.05;
            double &x = stride.wanted.x, &z = stride.wanted.z;
            while (x != 0 && !supported(x, 0)) {
                x = TowardsZero(x, step);
            }
            while (z != 0 && !supported(0, z)) {
                z = TowardsZero(z, step);
            }
            while (x != 0 && z != 0 && !supported(x, z)) {
                x = TowardsZero(x, step);
                z = TowardsZero(z, step);
            }
        }

        void stopAtEdge(JavaEdgeWalkers& walkers, const JavaTerrain& terrain, double depth) {
            for (const auto [actor, state, sneak, stride, side] : walkers.each()) {
                if (!state.onGround || !sneak.held) {
                    continue;
                }
                const auto world = terrain.around(state, side);
                const auto body = Body(state);
                stopAtEdge(stride, [&](double x, double z) {
                    return AnyCollision(world, Offset(body, x, -depth, z));
                });
            }
        }
    }

    void dropJava189Drift(JavaWalkers<ReadWrite<physics::State>> walkers) {
        for (const auto [actor, state] : walkers.each()) {
            dropDrift(state, 0.005);
        }
    }

    void dropJava1122Drift(JavaWalkers<ReadWrite<physics::State>> walkers) {
        for (const auto [actor, state] : walkers.each()) {
            dropDrift(state, 0.003);
        }
    }

    void beginJavaStride(JavaWalkers<Read<physics::State>, ReadWrite<Stride>> walkers) {
        for (const auto [actor, state, stride] : walkers.each()) {
            stride = {.from = {state.x, state.y, state.z}, .wanted = {state.vx, state.vy, state.vz}};
        }
    }

    void pullOutOfJavaBlock(
        JavaWalkers<ReadWrite<physics::State>, ReadWrite<Stride>, Read<JavaStuckInBlock>, Without<Spectator>>
            walkers,
        Change<JavaStuckInBlock> stuck) {
        for (const auto [actor, state, stride, block] : walkers.each()) {
            stride.wanted.x *= block.horizontal;
            stride.wanted.y *= block.vertical;
            stride.wanted.z *= block.horizontal;
            state.vx = state.vy = state.vz = 0;
            state.fallDistance = 0;
            stuck.remove(actor);
        }
    }

    void stopAtJava189Edge(JavaEdgeWalkers walkers, Shared<JavaTerrain> terrain) {
        stopAtEdge(walkers, *terrain, 1.0);
    }

    void stopAtJava1122Edge(JavaEdgeWalkers walkers, Shared<JavaTerrain> terrain) {
        stopAtEdge(walkers, *terrain, kStep);
    }

    void stopAtJava1201Edge(
        JavaWalkers<Read<physics::State>, Read<SneakInput>, Read<ArmorPerks>, ReadWrite<Stride>,
                    ReadWrite<BorderSide>, Without<Flying, Gliding, TravelsInWater>>
            walkers,
        Shared<JavaTerrain> terrain) {
        for (const auto [actor, state, sneak, armor, stride, side] : walkers.each()) {
            if (!sneak.held || stride.wanted.y > 0 || !state.onGround) {
                continue;
            }
            const auto around = terrain->around(state, side);
            const physics::java1201::PlayerWorld world(around, state, sneak.held, armor.leatherBoots);
            const auto body = Body(state);
            stopAtEdge(stride, [&](double x, double z) {
                return physics::java1201::Blocked(world, Offset(body, x, -kStep, z));
            });
        }
    }
}
