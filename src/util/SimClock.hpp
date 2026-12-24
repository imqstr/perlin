#pragma once
#include <atomic>
#include <chrono>
#include <cstdint>
#include <limits>

namespace perlin {
    // Replay playback and tests can freeze time and advance it by hand. The mode and the virtual time
    // share one atomic, so a thread never sees virtual mode paired with a stale time.
    class SimClock {
    public:
        using clock = std::chrono::steady_clock;
        static clock::time_point Now() {
            const int64_t ns = VirtualNs().load();
            if (ns == kRealTime)
                return clock::now();
            return clock::time_point(
                std::chrono::duration_cast<clock::duration>(std::chrono::nanoseconds(ns)));
        }
        static void EnterVirtual() {
            VirtualNs().store(
                std::chrono::duration_cast<std::chrono::nanoseconds>(clock::now().time_since_epoch())
                    .count());
        }
        static void ExitVirtual() {
            VirtualNs().store(kRealTime);
        }
        static bool IsVirtual() {
            return VirtualNs().load() != kRealTime;
        }
        static void Advance(double ms) {
            if (ms <= 0)
                return;
            const auto delta = static_cast<int64_t>(ms * 1.0e6);
            int64_t current = VirtualNs().load();
            // A failed exchange (another thread moved the clock, or a spurious failure) reloads current
            // and retries; leaving virtual mode ends the loop without touching real time.
            while (current != kRealTime && !VirtualNs().compare_exchange_weak(current, current + delta)) {}
        }

    private:
        static constexpr int64_t kRealTime = std::numeric_limits<int64_t>::min();
        static std::atomic<int64_t>& VirtualNs() {
            static std::atomic<int64_t> ns{kRealTime};
            return ns;
        }
    };
}
