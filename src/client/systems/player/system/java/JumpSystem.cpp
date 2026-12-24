#include "client/systems/player/system/java/JumpSystem.hpp"

#include "world/movement/java/1.20.1/Physics.hpp"

#include <algorithm>

namespace perlin::movement {
    namespace {
        void leapForward(physics::State& state) {
            const float yaw = state.yaw * 0.017453292f;
            state.vx -= physics::java189::JavaSin(yaw) * 0.2f;
            state.vz += physics::java189::JavaCos(yaw) * 0.2f;
        }

        bool risesInFluid(const physics::State& state, const FluidDepth& depth, const JumpInput& jump) {
            return jump.held && (!state.onGround || std::max(depth.water, depth.lava) > 0.4);
        }

        template <class Jumpers>
        void jumpFromGround(const Jumpers& jumpers, entt::entity actor, physics::State& state,
                            const JavaTerrain& terrain, Change<JumpCooldown>& cooldowns) {
            if (!state.onGround || jumpers.template has<JumpCooldown>(actor)) {
                return;
            }
            const auto* boost = jumpers.template find<JumpBoost>(actor);
            const float factor = physics::java1201::Support(state, terrain.cells).honey ? 0.5f : 1.0f;
            state.vy = 0.42f * factor + 0.1f * (boost ? boost->level : 0);
            cooldowns.put(actor);
            if (jumpers.template has<Sprinting>(actor)) {
                leapForward(state);
            }
        }
    }

    void coolJava189Jump(JavaWalkers<ReadWrite<JumpCooldown>, Read<JumpInput>> waiting,
                         Change<JumpCooldown> cooldowns) {
        for (const auto [actor, cooldown, jump] : waiting.each()) {
            if (--cooldown.ticks == 0 || !jump.held) {
                cooldowns.remove(actor);
            }
        }
    }

    void jumpJava189(
        JavaWalkers<ReadWrite<physics::State>, Read<JumpInput>, Maybe<JumpBoost, JumpCooldown, Sprinting>>
            jumpers,
        Change<JumpCooldown> cooldowns) {
        for (const auto [actor, state, jump] : jumpers.each()) {
            if (!jump.held) {
                continue;
            }
            if (state.inWater || state.inLava) {
                state.vy += 0.04f;
            } else if (state.onGround && !jumpers.has<JumpCooldown>(actor)) {
                state.vy = 0.42f;
                if (const auto* boost = jumpers.find<JumpBoost>(actor)) {
                    state.vy += 0.1f * boost->level;
                }
                cooldowns.put(actor);
                if (jumpers.has<Sprinting>(actor)) {
                    leapForward(state);
                }
            }
        }
    }

    void coolJava1201Jump(
        JavaWalkers<ReadWrite<JumpCooldown>, Read<physics::State>, Read<FluidDepth>, Read<JumpInput>,
                    Without<Flying, Gliding>, Maybe<TravelsInLava, TravelsInWater>>
            waiting,
        Change<JumpCooldown> cooldowns) {
        for (const auto [actor, cooldown, state, depth, jump] : waiting.each()) {
            if (waiting.hasAny<TravelsInLava, TravelsInWater>(actor) && risesInFluid(state, depth, jump)) {
                continue;
            }
            if (--cooldown.ticks == 0 || !jump.held) {
                cooldowns.remove(actor);
            }
        }
    }

    void
    jumpInJava1201Fluid(JavaWalkers<ReadWrite<physics::State>, Read<FluidDepth>, Read<JumpInput>,
                                    Maybe<JumpBoost, JumpCooldown, Sprinting, TravelsInLava, TravelsInWater>>
                            swimmers,
                        Shared<JavaTerrain> terrain, Change<JumpCooldown> cooldowns) {
        for (const auto [actor, state, depth, jump] : swimmers.each()) {
            if (!jump.held || !swimmers.hasAny<TravelsInLava, TravelsInWater>(actor)) {
                continue;
            }
            if (risesInFluid(state, depth, jump)) {
                state.vy += 0.04f;
            } else {
                jumpFromGround(swimmers, actor, state, *terrain, cooldowns);
            }
        }
    }

    void jumpJava1201(JavaWalkers<ReadWrite<physics::State>, Read<JumpInput>,
                                  Without<Flying, Gliding, TravelsInLava, TravelsInWater>,
                                  Maybe<JumpBoost, JumpCooldown, Sprinting>>
                          jumpers,
                      Shared<JavaTerrain> terrain, Change<JumpCooldown> cooldowns) {
        for (const auto [actor, state, jump] : jumpers.each()) {
            if (jump.held) {
                jumpFromGround(jumpers, actor, state, *terrain, cooldowns);
            }
        }
    }
}
