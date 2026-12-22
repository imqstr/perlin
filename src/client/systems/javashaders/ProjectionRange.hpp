#pragma once

#include <cmath>

namespace perlin::jshader {
    struct ProjectionRange {
        float nearPlane, farPlane;
    };

    inline ProjectionRange PackProjectionRange(float cameraNear, float cameraFar, float projectionScaleZ,
                                               float projectionOffsetZ) {
        if (std::isfinite(cameraNear) && std::isfinite(cameraFar) && cameraNear > 0 && cameraFar > cameraNear)
            return {cameraNear, cameraFar};
        // GL perspective matrix fallback for callers that lack camera metadata.
        if (std::isfinite(projectionScaleZ) && std::isfinite(projectionOffsetZ) && projectionScaleZ < -1.0f) {
            const float nearPlane = projectionOffsetZ / (projectionScaleZ - 1.0f);
            const float farPlane = projectionOffsetZ / (projectionScaleZ + 1.0f);
            if (std::isfinite(nearPlane) && std::isfinite(farPlane) && nearPlane > 0 && farPlane > nearPlane)
                return {nearPlane, farPlane};
        }
        return {0.05f, 1024.0f};
    }
}
