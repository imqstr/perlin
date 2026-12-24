#include "client/systems/player/system/bedrock/travel/CollisionSystem.hpp"

#include "client/systems/player/system/bedrock/travel/Posture.hpp"

#include <utility>

namespace perlin::movement {
    void findObstacles(
        Query<Read<physics::State>, Read<MoveRequest>, Read<physics::Attributes>, Read<ClimbAbility>,
              Maybe<FlightTravel, Flying, ForcedSneak, ScaffoldingContact, SneakInput>>
            actors,
        Shared<Terrain> terrain, Change<MoveSweep> sweeps) {
        for (const auto [actor, state, request, attributes, ability] : actors.each()) {
            const bool crouched = crouches(actors, actor) && !actors.has<FlightTravel>(actor);
            const auto body = physics::BoundingBox(state, crouched);
            const auto* scaffolding = actors.find<ScaffoldingContact>(actor);
            MoveSweep sweep;
            sweep.start = physics::collision::CollisionBox(body);
            sweep.obstacles = physics::collision::FindObstacles(
                *terrain->blocks, body, request.movement, attributes.maxAutoStep,
                {.fallThrough = scaffolding && scaffolding->descending,
                 .fallDistance = state.fallDistance,
                 .canStandOnSnow = ability.powderSnow});
            sweep.requested = sweep.obstacles.movement;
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
