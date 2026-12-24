#include "client/systems/player/system/bedrock/travel/JumpSystem.hpp"

#include "client/systems/player/system/bedrock/travel/Posture.hpp"
#include "world/movement/Jump.hpp"

#include <bit>

namespace perlin::movement {
    namespace bds = physics::bds;

    namespace {
        constexpr JumpDelay kDelay{10};
    }

    void swimUp(Query<ReadWrite<physics::State>, Read<JumpRequest>> actors) {
        for (const auto [actor, state, request] : actors.each()) {
            if (request == JumpRequest::Swim) {
                state.vy = static_cast<float>(state.vy) + 0.04f;
            } else if (request == JumpRequest::Hold) {
                state.vy = 0.0f;
            }
        }
    }

    void climbScaffolding(
        Query<ReadWrite<physics::State>, Read<JumpRequest>, Maybe<Flying, HeldByTeleport, JumpDelay>> actors,
        Change<JumpDelay> delays, Change<JumpStarted> started) {
        started.clear();
        for (const auto [actor, state, request] : actors.each()) {
            if (request != JumpRequest::Scaffolding) {
                continue;
            }
            state.vy = 0.15f;
            if (!actors.hasAny<Flying, HeldByTeleport, JumpDelay>(actor)) {
                started.put(actor);
            }
            delays.put(actor, kDelay);
        }
    }

    void jumpFromGround(
        Query<ReadWrite<physics::State>, Read<JumpRequest>, Read<physics::Attributes>, Read<StatusEffects>,
              Maybe<Flying, ForcedSneak, MovementScale, SneakInput, Sprinting>>
            actors,
        Shared<Terrain> terrain, Change<JumpDelay> delays, Change<JumpStarted> started) {
        for (const auto [actor, state, request, attributes, status] : actors.each()) {
            if (request != JumpRequest::Ground) {
                continue;
            }
            bds::JumpParameters jump;
            jump.bodyMinimumY = static_cast<float>(physics::BoundingBox(state, crouches(actors, actor)).y0);
            jump.position = physics::PositionOf(state);
            jump.velocity = physics::VelocityOf(state);
            jump.yaw = state.yaw;
            jump.sprinting = actors.has<Sprinting>(actor);
            jump.currentMovementMath = attributes.currentMovementMath;
            jump.customHeight = attributes.jumpHeight;
            if (status.jumpBoost != 0) {
                jump.effectAmplifier = std::bit_cast<int32_t>(static_cast<uint32_t>(status.jumpBoost) - 1);
            }
            const auto result = bds::GroundJump(jump, [&](bds::BlockPosition position) {
                return terrain->blocks->Query(position[0], position[1], position[2]).jumpProperties;
            });
            physics::SetVelocity(state, result.velocity);
            if (const auto* scale = actors.find<MovementScale>(actor)) {
                state.vy *= scale->jump;
            }
            delays.put(actor, kDelay);
            if (!actors.has<Flying>(actor)) {
                started.put(actor);
            }
        }
    }
}
