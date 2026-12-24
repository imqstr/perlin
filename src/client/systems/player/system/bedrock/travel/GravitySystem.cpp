#include "client/systems/player/system/bedrock/travel/GravitySystem.hpp"

#include "client/systems/player/system/bedrock/travel/Posture.hpp"
#include "world/movement/VerticalMotion.hpp"

#include <optional>

namespace perlin::movement {
    namespace bds = physics::bds;

    namespace {
        // The pull on somebody who walks or falls.
        std::optional<bds::Gravity> pullInAir(float velocity, bool weightless,
                                              const ScaffoldingContact* scaffolding, bool slowFalling,
                                              const MovementScale* scale) {
            bds::GravityFlags flags{.hasGravity = !weightless};
            if (scaffolding) {
                flags.inScaffolding = scaffolding->inside;
                flags.overScaffolding = scaffolding->over;
                flags.descendThroughBlock = scaffolding->descending;
            }
            auto pull = bds::GroundGravity(velocity, flags, slowFalling);
            if (pull && scale) {
                pull->acceleration *= scale->gravity;
            }
            return pull;
        }
    }

    void applyGravity(Query<ReadWrite<physics::State>, Has<Travelling>,
                            Without<ClimbsWall, FlightTravel, GlideTravel, HeldByTeleport>,
                            Maybe<BounceGravity, Gliding, LavaTravel, MovementScale, ScaffoldingContact,
                                  StatusEffects, Swimming, WaterTravel, Weightless>>
                          actors) {
        for (const auto [actor, state] : actors.each()) {
            const auto* status = actors.find<StatusEffects>(actor);
            if (status && status->levitation > 0) {
                continue;
            }
            const auto velocity = static_cast<float>(state.vy);
            std::optional<bds::Gravity> pull;
            if (actors.has<WaterTravel>(actor)) {
                pull = bds::PlayerWaterGravity(swims(actors, actor));
            } else if (actors.has<LavaTravel>(actor)) {
                pull = bds::Gravity{-0.02f, false};
            } else {
                pull =
                    pullInAir(velocity, actors.has<Weightless>(actor), actors.find<ScaffoldingContact>(actor),
                              status && status->slowFalling, actors.find<MovementScale>(actor));
            }
            if (pull) {
                const auto* bounced = actors.find<BounceGravity>(actor);
                state.vy = bds::ApplyGravity(velocity, state.fallDistance, *pull,
                                             bounced ? std::optional(bounced->correction) : std::nullopt);
            }
        }
    }
}
