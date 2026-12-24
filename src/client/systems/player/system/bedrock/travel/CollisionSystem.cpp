#include "client/systems/player/system/bedrock/travel/CollisionSystem.hpp"

#include "client/systems/player/system/bedrock/travel/Posture.hpp"

#include <utility>

namespace perlin::movement {
    namespace {
        // A correction can move the body so far that the remembered blocks are not around it any more.
        bool stillAround(const SeenObstacles& seen, physics::bds::Float3 at) {
            const float x = seen.from.x - at.x, y = seen.from.y - at.y, z = seen.from.z - at.z;
            return (y * y + x * x) + z * z < 4.0f;
        }
    }

    void findObstacles(
        Query<Read<physics::State>, Read<MoveRequest>, Read<physics::Attributes>, Read<ClimbAbility>,
              Maybe<FlightTravel, Flying, ForcedSneak, RememberedObstacles, ScaffoldingContact, SneakInput>>
            actors,
        Shared<Terrain> terrain, Change<MoveSweep> sweeps, Change<SeenObstacles> seen) {
        for (const auto [actor, state, request, attributes, ability] : actors.each()) {
            const bool crouched =
                actors.has<ForcedSneak>(actor) || (sneaks(actors, actor) && !actors.has<FlightTravel>(actor));
            const auto body = physics::BoundingBox(state, crouched);
            const auto* scaffolding = actors.find<ScaffoldingContact>(actor);
            const auto from = physics::PositionOf(state);
            const auto* remembered = actors.find<RememberedObstacles>(actor);
            const bool reuses = remembered && stillAround(remembered->seen, from);
            MoveSweep sweep;
            sweep.start = physics::collision::CollisionBox(body);
            sweep.obstacles = physics::collision::FindObstacles(
                *terrain->blocks, body, request.movement, attributes.maxAutoStep,
                {.fallThrough = scaffolding && scaffolding->descending,
                 .fallDistance = state.fallDistance,
                 .canStandOnSnow = ability.powderSnow},
                reuses ? &remembered->seen.obstacles : nullptr);
            sweep.requested = sweep.obstacles.movement;
            seen.put(actor, {from, sweep.obstacles});
            sweeps.put(actor, std::move(sweep));
        }
    }

    void collideWithBlocks(
        Query<ReadWrite<MoveSweep>, ReadWrite<physics::bds::RecoveryState>, Maybe<SeeksSpace>> actors) {
        for (const auto [actor, sweep, recovery] : actors.each()) {
            sweep.recoveryLimits = physics::bds::RecoveryLimits(recovery);
            sweep.resolved = physics::collision::Sweep(sweep.start, sweep.requested, sweep.obstacles.boxes,
                                                       sweep.recoveryLimits);
            physics::bds::UpdateRecovery(recovery, sweep.resolved.penetration >= 1.0e-6f,
                                         actors.has<SeeksSpace>(actor));
        }
    }
}
