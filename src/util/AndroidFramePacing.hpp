#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>

#ifdef __ANDROID__
#include <android/choreographer.h>
#include <android/looper.h>
#include <chrono>
#endif

namespace perlin::platform {
    // Preserve the ten-FPS stops and add common panel rates and multiples.
    inline constexpr std::array androidFrameCaps{
        10,  20,  30,  40,  45,  48,  50,  60,  70,  72,  80,  90,  96,  100, 110, 120, 130, 140, 144,
        150, 160, 165, 170, 180, 190, 200, 210, 220, 230, 240, 250, 260, 270, 280, 288, 290, 300};
    inline int AndroidFrameCap(float fraction) {
        const auto i =
            static_cast<std::size_t>(std::lround(std::clamp(fraction, 0.f, 1.f) * androidFrameCaps.size()));
        return i == androidFrameCaps.size() ? 0 : androidFrameCaps[i];
    }
    inline float AndroidFrameCapPosition(int cap) {
        if (cap <= 0)
            return 1.f;
        auto it = std::lower_bound(androidFrameCaps.begin(), androidFrameCaps.end(), cap);
        if (it == androidFrameCaps.end() || (it != androidFrameCaps.begin() && cap - it[-1] < *it - cap))
            --it;
        return static_cast<float>(it - androidFrameCaps.begin()) / androidFrameCaps.size();
    }

    class DisplayCadence {
    public:
        bool Accept(uint32_t nanos, int cap) {
            // The pre-29 callback delivers a 32-bit long on ARMv7. Unsigned
            // differences stay valid across a wrap between adjacent pulses.
            const uint32_t elapsed = nanos - last;
            last = nanos;
            if (cap <= 0 || cap != previousCap || elapsed > 150000000u) {
                previousCap = cap;
                phase = 0;
                return true;
            }
            constexpr int64_t frame = 1000000000;
            // Real panels are never exactly 60 or 120 Hz, and their pulses are not perfectly even.
            constexpr int64_t slack = frame / 50;
            const int64_t advance = static_cast<int64_t>(elapsed) * cap;
            if (advance >= frame - slack) {
                phase = 0;
                return true;
            }
            phase += advance;
            if (phase < frame - slack)
                return false;
            phase -= frame;
            // Without this, a tiny error adds up until a frame stays for one pulse too many.
            if (std::abs(phase) < slack / 2)
                phase = 0;
            return true;
        }

    private:
        uint32_t last = 0;
        int previousCap = -1;
        int64_t phase = 0;
    };

#ifdef __ANDROID__
    // Owned by the render thread. A queued callback can outlive a paused
    // session, so it never references an activity, renderer or stack frame.
    class AndroidFramePacer {
        using Clock = std::chrono::steady_clock;
        AChoreographer* choreographer = nullptr;
        DisplayCadence cadence;
        Clock::time_point retry{};
        bool pending = false;
        uint32_t pulse = 0;

        void Request() {
            if (pending)
                return;
            pending = true;
            AChoreographer_postFrameCallback(
                choreographer,
                [](long nanos, void* data) {
                    auto& self = *static_cast<AndroidFramePacer*>(data);
                    self.pulse = static_cast<uint32_t>(nanos);
                    self.pending = false;
                },
                this);
        }

    public:
        bool Wait(bool enabled, int cap) {
            if (!enabled || (cap > 0 && cap < 30) || Clock::now() < retry) {
                cadence = {};
                return false;
            }
            if (!choreographer) {
                // Never drain another subsystem's looper or the activity UI queue.
                if (ALooper_forThread() || !ALooper_prepare(0))
                    return false;
                choreographer = AChoreographer_getInstance();
                if (!choreographer)
                    return false;
            }
            using namespace std::chrono;
            // After a timeout, probe the outstanding callback without blocking.
            // A missing display signal must not create periodic long frames.
            if (retry != Clock::time_point{}) {
                if (pending)
                    ALooper_pollOnce(0, nullptr, nullptr, nullptr);
                if (pending) {
                    retry = Clock::now() + milliseconds(250);
                    return false;
                }
                retry = {};
            }
            const auto deadline = Clock::now() + milliseconds(50);
            Request();
            for (;;) {
                const auto left = ceil<milliseconds>(deadline - Clock::now()).count();
                if (left <= 0 || ALooper_pollOnce(static_cast<int>(left), nullptr, nullptr, nullptr) ==
                                     ALOOPER_POLL_ERROR) {
                    retry = Clock::now() + milliseconds(250);
                    cadence = {};
                    return false;
                }
                if (!pending) {
                    // Arm the next pulse before rendering. If swap already waited
                    // for it, the next poll can return immediately.
                    Request();
                    if (cadence.Accept(pulse, cap))
                        return true;
                }
            }
        }
    };
#endif
}
