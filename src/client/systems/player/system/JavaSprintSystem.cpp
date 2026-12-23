#include "client/systems/player/system/JavaSprintSystem.hpp"

#include "world/movement/java/1.12.2/Physics.hpp"
#include "world/movement/java/1.20.1/Physics.hpp"

namespace perlin::movement {
    namespace {
        constexpr float kFullPush = 0.8f;

        float forwardOf(const physics::java189::Controls& controls) {
            return physics::java189::InputForward(controls.forward, controls.sneak, controls.usingItem);
        }

        template <auto Update> void sprintLegacy(const JavaSprinters& actors, Change<Sprinting>& sprinting) {
            for (const auto [actor, state, controls, key, sneak, push, sprint, speed] : actors.each()) {
                const float forward = forwardOf(controls);
                bool sprints = actors.has<Sprinting>(actor);
                if (Update(sprints, sprint.ticksLeft, sprint.tapTicks, sneak.wasHeld(), push.held, forward,
                           state.onGround, state.horizontalCollision, key.held, !actors.has<Hungry>(actor),
                           controls.usingItem, actors.has<Blind>(actor))) {
                    speed.SetSprinting(sprints);
                }
                sprinting.set(actor, sprints);
                push.update(forward >= kFullPush);
            }
        }
    }

    void sprintJava189(JavaSprinters actors, Change<Sprinting> sprinting) {
        sprintLegacy<physics::java189::UpdateSprint>(actors, sprinting);
    }

    void sprintJava1122(JavaSprinters actors, Change<Sprinting> sprinting) {
        sprintLegacy<physics::java1122::UpdateSprint>(actors, sprinting);
    }

    void sprintJava1201(JavaSprinters actors, Shared<JavaTerrain> terrain, Change<Sprinting> sprinting) {
        for (const auto [actor, state, controls, key, sneak, push, sprint, speed] : actors.each()) {
            const physics::java1201::SprintInput intent{
                .forward = forwardOf(controls),
                .previousSneak = sneak.wasHeld(),
                .previousForward = push.held,
                .key = key.held,
                .enoughFood = !actors.has<Hungry>(actor),
                .usingItem = controls.usingItem,
                .blind = actors.has<Blind>(actor),
                .underwater = state.inWater && physics::java1201::Underwater(state, *terrain->blocks),
                .riding = actors.has<JavaVehicle>(actor),
            };
            bool sprints = actors.has<Sprinting>(actor);
            if (physics::java1201::UpdateSprint(state, intent, sprints, sprint.tapTicks)) {
                speed.SetSprinting(sprints);
            }
            sprinting.set(actor, sprints);
            push.update(intent.forward >= kFullPush);
        }
    }
}
