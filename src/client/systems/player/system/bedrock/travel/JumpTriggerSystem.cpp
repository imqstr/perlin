#include "client/systems/player/system/bedrock/travel/JumpTriggerSystem.hpp"

#include "client/systems/player/system/bedrock/travel/Posture.hpp"
#include "world/movement/JumpRequests.hpp"
#include "world/movement/PlayerCollision.hpp"

#include <vector>

namespace perlin::movement {
    namespace bds = physics::bds;

    namespace {
        // Powder snow holds nobody who has no leather boots, so it cannot be jumped from.
        bool standsOnPowderSnow(const physics::World& blocks, const physics::State& state, bool crouched) {
            if (!physics::FeetBlock(state, blocks).powderSnow) {
                return false;
            }
            auto probe = physics::BoundingBox(state, crouched);
            probe.y0 = probe.y1 = static_cast<float>(probe.y0) - 0.2f;
            thread_local std::vector<physics::Box> scratch;
            return physics::collision::NoCollision(blocks, probe, scratch);
        }

        bool mayLeaveGround(const ScaffoldingContact& scaffolding, bool powderSnow, bool boots) {
            const uint64_t flags = (scaffolding.inside ? 0x20 : 0) | (scaffolding.over ? 0x40 : 0) |
                                   (scaffolding.descending ? 0x80 : 0);
            return bds::GroundJumpAllowed(
                flags, powderSnow,
                [&] {
                    return boots;
                },
                [] {
                    return false;
                });
        }
    }

    void holdJump(Query<Read<JumpInput>, Maybe<WasFlying>> actors, Change<Jumping> jumping) {
        for (const auto [actor, key] : actors.each()) {
            jumping.set(actor, key.held && !actors.has<WasFlying>(actor));
        }
    }

    void
    triggerJump(Query<Read<physics::State>, Read<SwimAmount>, Read<ClimbAbility>, Has<Jumping, Travelling>,
                      Maybe<Flying, ForcedSneak, Gliding, HeadInWater, HeldByTeleport, JumpDelay,
                            ScaffoldingContact, SneakInput, Swimming>>
                    jumpers,
                Shared<Terrain> terrain, Change<JumpRequest> requests) {
        for (const auto [actor, state, swim, ability] : jumpers.each()) {
            const bool changesPose = swim.value > 0.0f && swim.value < 1.0f;
            if (changesPose || (swims(jumpers, actor) && !jumpers.has<HeadInWater>(actor))) {
                if (state.inWater) {
                    requests.put(actor, JumpRequest::Hold);
                }
                continue;
            }
            const auto* contact = jumpers.find<ScaffoldingContact>(actor);
            const auto scaffolding = contact ? *contact : ScaffoldingContact{};
            if ((scaffolding.inside || scaffolding.ascendable) && !scaffolding.descending) {
                requests.put(actor, JumpRequest::Scaffolding);
            } else if (state.onClimbable) {
                requests.put(actor, JumpRequest::Climb);
            } else if (state.inWater || state.inLava) {
                requests.put(actor, JumpRequest::Swim);
            } else if (jumpers.has<Gliding>(actor) && !jumpers.has<HeldByTeleport>(actor)) {
                continue;
            } else if (state.onGround && !jumpers.has<JumpDelay>(actor) &&
                       mayLeaveGround(scaffolding,
                                      standsOnPowderSnow(*terrain->blocks, state, crouches(jumpers, actor)),
                                      ability.powderSnow)) {
                requests.put(actor, JumpRequest::Ground);
            }
        }
    }
}
