#include "client/features/interaction/JavaCombat.hpp"

#include "client/systems/multiplayer/java/GameSession.hpp"
#include "client/systems/particle/ParticleSystem.hpp"
#include "client/systems/player/LocalPlayer.hpp"
#include "world/movement/java/1.8.9/Physics.hpp"

#include <algorithm>

namespace perlin::interaction::combat {
    namespace {
        using namespace physics::java1201;

        physics::Box boxOf(const entity::Entity& entity) {
            const double half = entity.boxWidth / 2.0;
            return {entity.pos.x - half,
                    entity.pos.y,
                    entity.pos.z - half,
                    entity.pos.x + half,
                    entity.pos.y + entity.boxHeight,
                    entity.pos.z + half};
        }

        void push(java::GameSession& live, const entity::Entity& target, Velocity velocity) {
            live.Entities().PredictJavaImpulse(target, {velocity[0], velocity[1], velocity[2]});
        }

        Velocity knockedBack(const entity::Entity& target, double strength, float yaw) {
            const float angle = yaw * 0.017453292f;
            return LivingKnockback({target.vel.x, target.vel.y, target.vel.z}, target.onGround,
                                   target.javaKnockbackResistance, strength, physics::java189::JavaSin(angle),
                                   -physics::java189::JavaCos(angle));
        }

        void sweep(java::GameSession& live, const physics::State& state, const entity::Entity& target) {
            const auto primary = boxOf(target);
            for (const auto& candidate : live.Entities().Snapshot()) {
                if (!candidate.javaEdition || candidate.isSelf || candidate.spectator ||
                    candidate.runtimeId == target.runtimeId ||
                    candidate.runtimeId == live.Movement().RuntimeId()) {
                    continue;
                }
                const bool living = candidate.isPlayer || candidate.health >= 0 ||
                                    candidate.attributes.contains("minecraft:health") ||
                                    candidate.type == "minecraft:armor_stand";
                if (!living || candidate.boxWidth <= 0 || candidate.boxHeight <= 0 ||
                    !WithinSweep(state, primary, boxOf(candidate))) {
                    continue;
                }
                if (!live.javaWorld.Allied(candidate.isPlayer ? candidate.name : candidate.uuid)) {
                    push(live, candidate, knockedBack(candidate, 0.4f, state.yaw));
                }
            }
        }
    }

    bool blinded(java::GameSession& live) {
        constexpr int blindness = 15;
        return std::ranges::any_of(live.Player().EffectsAt(live.Movement().LastAuthTick()),
                                   [](const auto& effect) {
                                       return effect.id == blindness;
                                   });
    }

    AttackInput describe(java::GameSession& live, const LocalPlayer& player, bool charged) {
        AttackInput input;
        input.charged = charged;
        input.sprinting = player.Sprinting();
        input.speed = live.javaPlayer.MovementSpeed();
        input.riding = live.Movement().RidingUid() != 0;
        input.blind = blinded(live);
        input.walked = player.WalkedLastTick();
        return input;
    }

    void attack(java::GameSession& live, LocalPlayer& player, particle::ParticleSystem& particles,
                const entity::Entity& target, const AttackInput& input, bool sharp) {
        const auto& state = player.State();
        const auto result = PredictAttack(state, input, target.type);
        if (!result.accepted) {
            return;
        }
        if (result.knockback > 0) {
            push(live, target,
                 target.isPlayer ? knockedBack(target, result.knockback * 0.5f, state.yaw)
                                 : ObjectKnockback({target.vel.x, target.vel.y, target.vel.z},
                                                   result.knockback, state.yaw));
            player.JavaAttackKnockback(live);
        }
        if (result.sweep) {
            sweep(live, state, target);
        }
        if (result.critical) {
            particles.AddJavaCrit(target.runtimeId, target.pos, target.boxWidth, target.boxHeight, false);
        }
        if (sharp) {
            particles.AddJavaCrit(target.runtimeId, target.pos, target.boxWidth, target.boxHeight, true);
        }
    }
}
