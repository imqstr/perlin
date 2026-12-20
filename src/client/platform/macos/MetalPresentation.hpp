#pragma once

#include <atomic>

namespace perlin::platform {
    // The render thread samples these once per FPS interval. Metal delivers
    // presentation callbacks asynchronously, sometimes in the next interval.
    struct MetalPresentation {
        inline static std::atomic<bool> submitted{false};
        inline static std::atomic<int> displayed{0};

        static int TakeDisplayed() {
            const bool active = submitted.exchange(false, std::memory_order_relaxed);
            const int count = displayed.exchange(0, std::memory_order_relaxed);
            return active || count ? count : -1;
        }
    };
}
