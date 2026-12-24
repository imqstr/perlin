#pragma once
#include <algorithm>

namespace perlin::web_detail {
    enum class ScheduleMode { Refresh, Immediate, Timer };
    struct Schedule {
        ScheduleMode mode;
        // Refresh counts display frames. Timer uses milliseconds.
        int interval;
        bool operator==(const Schedule&) const = default;
    };
    inline int FrameCap(int requested, int backgroundCap, bool background, bool minimized, bool exporting) {
        if (exporting)
            return 0;
        constexpr int kMinimizedFps = 5;
        const int awayCap = minimized ? kMinimizedFps : (background ? std::max(1, backgroundCap) : 0);
        if (requested <= 0)
            return awayCap;
        return awayCap > 0 ? std::min(requested, awayCap) : requested;
    }
    inline Schedule ChooseSchedule(bool vsync, int cap, bool waitingForGpu, bool background) {
        if (vsync && !background)
            return {ScheduleMode::Refresh, 1};
        // A yielding task loop decouples engine rendering from compositor vsync.
        // Use timers during backpressure/capped operation to avoid a busy spin.
        if (background || cap > 0) {
            const int intervalMs = 1000 / std::max(1, cap);
            return {ScheduleMode::Timer, std::max(1, intervalMs)};
        }
        if (waitingForGpu)
            return {ScheduleMode::Timer, 1};
        return {ScheduleMode::Immediate, 0};
    }
}
