#pragma once

namespace perlin::movement {
    struct CameraSteering {
        enum class Scheme {
            None = -1,
            LockedPlayerRelativeStrafe,
            CameraRelative,
            CameraRelativeStrafe,
            PlayerRelative,
            PlayerRelativeStrafe
        };
        Scheme scheme = Scheme::None;
        float yaw = 0;
    };
}
