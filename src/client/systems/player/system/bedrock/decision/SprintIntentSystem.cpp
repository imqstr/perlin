#include "client/systems/player/system/bedrock/decision/SprintIntentSystem.hpp"
#include "client/systems/player/system/bedrock/decision/SprintAxis.hpp"

#include <cmath>

namespace perlin::movement {
    namespace {
        bool runsForward(const physics::MoveVector& move) {
            return move.forward > 0.0f &&
                   std::sqrt(move.forward * move.forward + move.strafe * move.strafe) >= kSprintAxis &&
                   std::fabs(move.strafe) <= kSprintAxis;
        }

        // The last move did not get anywhere along its main axis.
        bool isStuck(const physics::State& state, const MoveAttempt& attempt) {
            const float x = std::fabs(attempt.x), z = std::fabs(attempt.z);
            const bool stuckX = x > z && std::fabs(static_cast<float>(state.x) - attempt.fromX) < 0.00005f;
            const bool stuckZ = z > x && std::fabs(static_cast<float>(state.z) - attempt.fromZ) < 0.00005f;
            return stuckX || stuckZ;
        }
    }

    void requestSprinting(Query<Read<physics::State>, Read<physics::MoveVector>, Read<ForwardPush>,
                                Read<SneakInput>, Read<SprintInput>,
                                Maybe<Blind, Flying, Hungry, ItemUseSlowdown, Jumping, MoveAttempt, SprintTap,
                                      Sprinting, SprintsByKey, Swimming, TouchInput, TouchesWater>>
                              actors,
                          Change<SprintTap> taps, Change<SprintsByKey> byKey, Change<SprintWish> wishes,
                          Change<SprintReleased> releases, Change<SprintRequest> requests) {
        requests.clear();
        wishes.clear();
        releases.clear();
        for (const auto [actor, state, move, push, sneak, key] : actors.each()) {
            const bool sprints = actors.has<Sprinting>(actor);
            if (actors.has<ItemUseSlowdown>(actor)) {
                if (sprints) {
                    requests.put(actor, SprintRequest::Stop);
                }
                continue;
            }
            const bool hungry = actors.has<Hungry>(actor), inWater = actors.has<TouchesWater>(actor);
            bool starts = false;
            if (!sprints && push.held && !hungry && !actors.has<Blind>(actor)) {
                const bool steady = inWater || state.onGround || actors.has<Flying>(actor);
                const bool tapped = push.pressed && !sneak.wasHeld() && steady;
                starts = key.held || (tapped && actors.has<SprintTap>(actor));
                if (tapped && !starts) {
                    taps.put(actor);
                }
                if (starts) {
                    byKey.set(actor, key.held);
                }
            }
            if (!sprints && !starts) {
                continue;
            }
            // On touch, releasing the sprint button ends the sprint it started.
            const bool released = !key.held && actors.has<SprintsByKey, TouchInput>(actor);
            const auto* attempt = actors.find<MoveAttempt>(actor);
            if (released) {
                releases.put(actor);
            }
            const bool blocked = released || !runsForward(move) || (attempt && isStuck(state, *attempt));
            if (!blocked) {
                wishes.put(actor);
            }
            const bool stops = actors.has<Swimming>(actor)
                                   ? !inWater
                                   : (inWater && actors.has<Jumping>(actor)) || blocked || hungry;
            if (sprints && stops) {
                requests.put(actor, SprintRequest::Stop);
            } else if (starts && !stops) {
                requests.put(actor, SprintRequest::Start);
            }
        }
    }
}
