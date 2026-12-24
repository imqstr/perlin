#include "server/TickTimer.hpp"

#include "util/Log.hpp"

#include <cstdlib>
#include <string>

namespace perlin::server {
    TickTimer::TickTimer() : first(Clock::now()), last(first) {
        steps.reserve(32);
    }

    void TickTimer::Mark(const char* step) {
        const auto now = Clock::now();
        steps.emplace_back(step, std::chrono::duration<double, std::milli>(now - last).count());
        last = now;
    }

    void TickTimer::Report(uint64_t tick) const {
        const double total = std::chrono::duration<double, std::milli>(last - first).count();
        static const bool profiling = std::getenv("PERLITE_TICK_PROFILE") != nullptr;
        if (total < (profiling ? 50.0 : 250.0))
            return;
        static Clock::time_point lastReport{};
        if (!profiling && last - lastReport < std::chrono::seconds(10))
            return;
        lastReport = last;
        std::string line =
            "Slow tick " + std::to_string(tick) + " (" + std::to_string(static_cast<int>(total)) + " ms):";
        for (const auto& [step, ms] : steps)
            if (ms >= 1.0)
                line += std::string(" ") + step + " " + std::to_string(static_cast<int>(ms)) + " ms";
        LogWarn("perlite", "{}", line);
    }
}
