#include "client/systems/model/system/StartTickSystem.hpp"

namespace perlin::entity {
    void startTick(Query<ReadWrite<Actor>> actors) {
        for (const auto [handle, e] : actors.each()) {
            e.prevPos = e.pos;
            e.prevPitch = e.pitch;
            e.prevYaw = e.yaw;
            e.prevHeadYaw = e.headYaw;
            e.prevFlightAngles = e.flightAngles;
            e.ticked = true;
            if (e.fuseTicks > 0) {
                --e.fuseTicks;
            }
            if (e.arrowShakeTicks > 0) {
                --e.arrowShakeTicks;
            }
        }
    }
}
