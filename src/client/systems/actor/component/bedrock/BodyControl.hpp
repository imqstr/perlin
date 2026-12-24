#pragma once
#include <cstdint>

namespace perlin::entity {
    struct BodyControl {
        uint64_t hurriesWhile = 0;
        float watchedHeadYaw = 0.0f;
        int calmTicks = 0;

        void watch(float headYaw) {
            watchedHeadYaw = headYaw;
            calmTicks = 0;
        }
    };
}
