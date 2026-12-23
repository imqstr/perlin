#include "client/systems/model/system/StartTickSystem.hpp"

#include "client/systems/model/component/Actor.hpp"

namespace perlin::entity {
    void startTick(entt::registry& world) {
        for (const auto [handle, e] : world.view<Actor>().each()) {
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
