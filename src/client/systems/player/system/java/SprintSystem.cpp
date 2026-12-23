#include "client/systems/player/system/java/SprintSystem.hpp"

#include "world/movement/java/1.20.1/Physics.hpp"

namespace perlin::movement {
    namespace {
        constexpr float kFullPush = 0.8f;

        float pushOf(const StickInput& stick, const SneakInput& sneak, bool slowedByItem) {
            float forward = stick.forward;
            if (sneak.held) {
                forward = static_cast<float>(double(forward) * .3);
            }
            if (slowedByItem) {
                forward *= .2f;
            }
            return forward;
        }

        // Starts before it stops, so a wall ends a sprint that the key started in the same tick.
        template <class Start, class Stop>
        void sprintLegacy(const JavaSprinters<>& actors, Change<Sprinting>& sprinting,
                          Change<SprintTap>& taps, Start started, Stop stopped) {
            for (const auto [actor, state, stick, key, sneak, push, speed] : actors.each()) {
                const bool slowed = actors.has<SlowedByItem>(actor), hungry = actors.has<Hungry>(actor);
                const float forward = pushOf(stick, sneak, slowed);
                const bool canStart = forward >= kFullPush && !hungry && !slowed && !actors.has<Blind>(actor);
                const bool pushes = state.onGround && !sneak.wasHeld() && !push.held;
                bool sprints = actors.has<Sprinting>(actor);
                if (!sprints && canStart) {
                    sprints = key.held || (pushes && actors.has<SprintTap>(actor));
                    if (sprints) {
                        speed.SetSprinting(true);
                        started(actor);
                    } else if (pushes) {
                        taps.put(actor);
                    }
                }
                if (sprints && (forward < kFullPush || state.horizontalCollision || hungry)) {
                    sprints = false;
                    speed.SetSprinting(false);
                    stopped(actor);
                }
                sprinting.set(actor, sprints);
                push.update(forward >= kFullPush);
            }
        }
    }

    void endLongJava189Sprint(Query<ReadWrite<SprintTimer>, ReadWrite<java::MovementAttribute>> timed,
                              Change<SprintTimer> timers, Change<Sprinting> sprinting) {
        for (const auto [actor, timer, speed] : timed.each()) {
            if (--timer.ticks == 0) {
                timers.remove(actor);
                sprinting.remove(actor);
                speed.SetSprinting(false);
            }
        }
    }

    void ageJava189SprintTaps(Query<ReadWrite<SprintTap>, Maybe<SlowedByItem>> tapping,
                              Change<SprintTap> taps) {
        for (const auto [actor, tap] : tapping.each()) {
            if (--tap.ticks == 0 || tapping.has<SlowedByItem>(actor)) {
                taps.remove(actor);
            }
        }
    }

    void ageJava1201SprintTaps(Query<ReadWrite<SprintTap>, Read<SneakInput>, Maybe<SlowedByItem>> tapping,
                               Change<SprintTap> taps) {
        for (const auto [actor, tap, sneak] : tapping.each()) {
            if (--tap.ticks == 0 || sneak.wasHeld() || tapping.has<SlowedByItem>(actor)) {
                taps.remove(actor);
            }
        }
    }

    void sprintJava189(JavaSprinters<> actors, Change<Sprinting> sprinting, Change<SprintTap> taps,
                       Change<SprintTimer> timers) {
        sprintLegacy(
            actors, sprinting, taps,
            [&](entt::entity actor) {
                timers.put(actor);
            },
            [&](entt::entity actor) {
                timers.remove(actor);
            });
    }

    void sprintJava1122(JavaSprinters<> actors, Change<Sprinting> sprinting, Change<SprintTap> taps) {
        sprintLegacy(actors, sprinting, taps, [](entt::entity) {}, [](entt::entity) {});
    }

    void sprintJava1201(JavaSprinters<Gliding, JavaVehicle, Swimming> actors, Shared<JavaTerrain> terrain,
                        Change<Sprinting> sprinting, Change<SprintTap> taps) {
        for (const auto [actor, state, stick, key, sneak, push, speed] : actors.each()) {
            const bool slowed = actors.has<SlowedByItem>(actor), hungry = actors.has<Hungry>(actor);
            const bool underwater = state.inWater && physics::java1201::Underwater(state, *terrain->blocks);
            const float forward = pushOf(stick, sneak, slowed);
            const bool moves = forward > 1e-5f;
            const bool sprinted = actors.has<Sprinting>(actor);
            const bool canStart = !sprinted && (underwater ? moves : forward >= 0.8) && !hungry && !slowed &&
                                  !actors.hasAny<Blind, Gliding, JavaVehicle>(actor);
            bool sprints = sprinted;
            if (canStart && (state.onGround || underwater) && !sneak.wasHeld() && !push.held) {
                if (key.held || actors.has<SprintTap>(actor)) {
                    sprints = true;
                } else {
                    taps.put(actor);
                }
            }
            if (canStart && key.held && (!state.inWater || underwater)) {
                sprints = true;
            }
            const bool released = !moves || hungry;
            const bool ends = actors.has<Swimming>(actor)
                                  ? !state.inWater || (!state.onGround && released)
                                  : released || state.horizontalCollision || (state.inWater && !underwater);
            if (ends) {
                sprints = false;
            }
            if (sprints != sprinted) {
                speed.SetSprinting(sprints);
            }
            sprinting.set(actor, sprints);
            push.update(forward >= kFullPush);
        }
    }

    void slowJavaAttacker(Query<ReadWrite<physics::State>> attackers, Change<Sprinting> sprinting,
                          Change<SprintTimer> timers) {
        for (const auto [actor, state] : attackers.each()) {
            state.vx *= 0.6;
            state.vz *= 0.6;
            sprinting.remove(actor);
            timers.remove(actor);
        }
    }
}
