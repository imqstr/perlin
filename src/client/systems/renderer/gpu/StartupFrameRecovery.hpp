#pragma once

#include <chrono>

namespace perlin::gpu {
    // Retry a failed initial surface without changing the configured renderer.
    // Once a normal frame is submitted, regular surface recovery takes over.
    class StartupFrameRecovery {
    public:
        using Clock = std::chrono::steady_clock;
        enum class Action { None, FirstMiss, Recreate, Report };

        Action Observe(bool submitted, bool drawable, Clock::time_point now) {
            if (complete)
                return Action::None;
            if (submitted) {
                complete = true;
                return Action::None;
            }
            if (!drawable) {
                waiting = false;
                return Action::None;
            }
            if (!waiting) {
                waiting = true;
                since = now;
                return retries == 0 ? Action::FirstMiss : Action::None;
            }
            const auto delay = retries == 0 ? firstFrameTimeout : retryTimeout;
            if (now - since < delay || retries > maxRecreations)
                return Action::None;
            since = now;
            return ++retries <= maxRecreations ? Action::Recreate : Action::Report;
        }

        bool Complete() const {
            return complete;
        }

    private:
        static constexpr auto firstFrameTimeout = std::chrono::seconds(2);
        static constexpr auto retryTimeout = std::chrono::seconds(6);
        static constexpr unsigned maxRecreations = 2;

        bool complete = false, waiting = false;
        // The observation after the last recreation reports the failure once.
        unsigned retries = 0;
        Clock::time_point since{};
    };
}
