#include "client/systems/actor/system/shared/StartTickSystem.hpp"

namespace perlin::entity {
    void startTick(Query<Read<Transform>, ReadWrite<PreviousTransform>> actors,
                   Query<Read<Transform>, Without<Ticked>> fresh, Change<Ticked> ticked,
                   Query<ReadWrite<ProjectileView>> projectiles, Query<ReadWrite<Fuse>> fuses) {
        for (const auto [actor, transform, previous] : actors.each()) {
            previous.set(transform);
        }
        for (const auto [actor, transform] : fresh.each()) {
            ticked.put(actor);
        }
        for (const auto [actor, view] : projectiles.each()) {
            view.prevFlightAngles = view.flightAngles;
            if (view.arrowShakeTicks > 0) {
                --view.arrowShakeTicks;
            }
        }
        for (const auto [actor, fuse] : fuses.each()) {
            if (fuse.fuseTicks > 0) {
                --fuse.fuseTicks;
            }
        }
    }
}
