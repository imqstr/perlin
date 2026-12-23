#include "client/systems/model/system/StartTickSystem.hpp"

namespace perlin::entity {
    void startTick(Query<Read<Transform>, ReadWrite<PreviousTransform>, ReadWrite<Actor>> actors,
                   Change<Ticked> ticked) {
        for (const auto [actor, transform, previous, e] : actors.each()) {
            previous.set(transform);
            e.prevFlightAngles = e.flightAngles;
            ticked.set(actor, true);
            if (e.fuseTicks > 0) {
                --e.fuseTicks;
            }
            if (e.arrowShakeTicks > 0) {
                --e.arrowShakeTicks;
            }
        }
    }
}
