#include "client/systems/player/system/java/LadderSystem.hpp"

#include <algorithm>

namespace perlin::movement {
    namespace {
        constexpr double kClimbSpeed = 0.15f;

        void limitSideways(physics::State& state) {
            state.vx = std::clamp(state.vx, -kClimbSpeed, kClimbSpeed);
            state.vz = std::clamp(state.vz, -kClimbSpeed, kClimbSpeed);
        }
    }

    void senseJavaLadder(JavaWalkers<ReadWrite<physics::State>, Maybe<Spectator>> walkers,
                         Shared<JavaTerrain> terrain) {
        for (const auto [actor, state] : walkers.each()) {
            state.onClimbable =
                !walkers.has<Spectator>(actor) && terrain->blockAt(state.x, state.y, state.z).climbable;
        }
    }

    void clingToJava189Ladder(JavaWalkers<ReadWrite<physics::State>, Read<SneakInput>,
                                          Without<Gliding, TravelsInLava, TravelsInWater>>
                                  climbers) {
        for (const auto [actor, state, sneak] : climbers.each()) {
            if (!state.onClimbable) {
                continue;
            }
            limitSideways(state);
            state.vy = std::max(state.vy, -0.15);
            if (sneak.held && state.vy < 0) {
                state.vy = 0;
            }
            state.fallDistance = 0;
        }
    }

    void clingToJava1201Ladder(JavaWalkers<ReadWrite<physics::State>, Read<SneakInput>,
                                           Without<Flying, Gliding, TravelsInLava, TravelsInWater>>
                                   climbers,
                               Shared<JavaTerrain> terrain) {
        for (const auto [actor, state, sneak] : climbers.each()) {
            if (!state.onClimbable) {
                continue;
            }
            limitSideways(state);
            const bool holds =
                sneak.held && terrain->blockAt(state.x, state.y, state.z).scaffoldingStability < 0;
            state.vy = std::max(state.vy, holds ? 0.0 : -kClimbSpeed);
            state.fallDistance = 0;
        }
    }

    void climbJava189Ladder(
        JavaWalkers<ReadWrite<physics::State>, Without<Flying, Gliding, TravelsInLava, TravelsInWater>>
            climbers,
        Shared<JavaTerrain> terrain) {
        for (const auto [actor, state] : climbers.each()) {
            if (state.horizontalCollision && terrain->blockAt(state.x, state.y, state.z).climbable) {
                state.vy = 0.2;
            }
        }
    }

    void climbJava1201Ladder(JavaWalkers<ReadWrite<physics::State>, Read<JumpInput>, Read<ArmorPerks>,
                                         Without<Flying, Gliding, TravelsInLava, TravelsInWater>>
                                 climbers,
                             Shared<JavaTerrain> terrain) {
        for (const auto [actor, state, jump, armor] : climbers.each()) {
            if (!state.horizontalCollision && !jump.held) {
                continue;
            }
            const auto feet = terrain->blockAt(state.x, state.y, state.z);
            if (feet.climbable || (feet.powderSnow && armor.leatherBoots)) {
                state.vy = 0.2;
            }
        }
    }
}
