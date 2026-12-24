#include "client/systems/player/system/java/MoveInputSystem.hpp"

#include "world/movement/java/1.20.1/Physics.hpp"

#include <algorithm>
#include <numbers>

namespace perlin::movement {
    namespace {
        void scale(physics::MoveVector& move, float factor) {
            move.forward *= factor;
            move.strafe *= factor;
        }

        void face(Heading& heading, float radians) {
            heading.sine = physics::java189::JavaSin(radians);
            heading.cosine = physics::java189::JavaCos(radians);
        }
    }

    void readJava189Stick(
        JavaWalkers<Read<StickInput>, Read<SneakInput>, ReadWrite<physics::MoveVector>> walkers) {
        for (const auto [actor, stick, sneak, move] : walkers.each()) {
            move = {stick.forward, stick.strafe};
            if (sneak.held) {
                move.forward = static_cast<float>(double(move.forward) * .3);
                move.strafe = static_cast<float>(double(move.strafe) * .3);
            }
        }
    }

    void readJava1201Stick(
        JavaWalkers<Read<physics::State>, Read<StickInput>, Read<SneakInput>, Read<ArmorPerks>,
                    ReadWrite<physics::MoveVector>, ReadWrite<BorderSide>, Maybe<Crawling, Flying, Swimming>>
            walkers,
        Shared<JavaTerrain> terrain) {
        using namespace physics::java1201;
        for (const auto [actor, state, stick, sneak, armor, move, side] : walkers.each()) {
            const auto around = terrain->around(state, side);
            const PlayerWorld world(around, state, sneak.held, armor.leatherBoots);
            const auto body = physics::java189::Body(state);
            const bool crouches = !walkers.hasAny<Flying, Swimming>(actor) && FitsPose(world, body, 1.5f) &&
                                  (sneak.held || !FitsPose(world, body, 1.8f));
            move = {stick.forward, stick.strafe};
            if (crouches || (walkers.has<Crawling>(actor) && !state.inWater)) {
                scale(move, std::clamp(0.3f + 0.15f * armor.swiftSneak, 0.0f, 1.0f));
            }
        }
    }

    void slowJavaItemUse(JavaWalkers<ReadWrite<physics::MoveVector>, Has<SlowedByItem>> users) {
        for (const auto [actor, move] : users.each()) {
            scale(move, 0.2f);
        }
    }

    void dampJavaMove(JavaWalkers<ReadWrite<physics::MoveVector>> walkers) {
        for (const auto [actor, move] : walkers.each()) {
            scale(move, 0.98f);
        }
    }

    void faceJava189(JavaWalkers<Read<physics::State>, ReadWrite<Heading>> walkers) {
        for (const auto [actor, state, heading] : walkers.each()) {
            face(heading, (state.yaw * std::numbers::pi_v<float>) / 180.0f);
        }
    }

    void faceJava1122(JavaWalkers<Read<physics::State>, ReadWrite<Heading>> walkers) {
        for (const auto [actor, state, heading] : walkers.each()) {
            face(heading, state.yaw * .017453292f);
        }
    }
}
