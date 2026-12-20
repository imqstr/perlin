#pragma once

#include <atomic>

namespace perlin::platform {
    // The render thread samples these once per FPS interval. Metal delivers
    // presentation callbacks asynchronously, sometimes in the next interval.
    struct MetalPresentation {
        inline static std::atomic<bool> skipped{false};
        inline static std::atomic<int> displayed{0};

        static void OnPresented(bool shown) noexcept {
            if (shown)
                displayed.fetch_add(1, std::memory_order_relaxed);
            else
                skipped.store(true, std::memory_order_relaxed);
        }

        // Older local Conduit checkouts have no presentation feedback.
        template <class Desc> static void Configure(Desc& desc) {
            if constexpr (requires {
                              desc.async_acquire = true;
                              desc.on_presented = OnPresented;
                          }) {
                desc.async_acquire = true;
                desc.on_presented = OnPresented;
            }
        }

        static int TakeDisplayed() {
            const bool active = skipped.exchange(false, std::memory_order_relaxed);
            const int count = displayed.exchange(0, std::memory_order_relaxed);
            return active || count ? count : -1;
        }
    };
}
