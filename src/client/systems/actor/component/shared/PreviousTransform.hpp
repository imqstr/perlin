#pragma once
#include "client/systems/actor/component/shared/Transform.hpp"

namespace perlin::entity {
    struct PreviousTransform {
        glm::dvec3 prevPos{0.0};
        float prevPitch = 0, prevYaw = 0, prevHeadYaw = 0;

        void set(const ActorPose& pose) {
            prevPos = pose.pos;
            prevPitch = pose.pitch;
            prevYaw = pose.yaw;
            prevHeadYaw = pose.headYaw;
        }
    };
}
