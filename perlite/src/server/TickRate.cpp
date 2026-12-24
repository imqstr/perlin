#include "server/TickRate.hpp"

#include "util/Log.hpp"
#include "server/EmbeddedPause.hpp"
#include "util/Strings.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <numeric>
#include <sstream>
#include <utility>
#include <vector>

namespace perlin::server {
    namespace {
        // "10", "10t", "5s" or "1d" in ticks.
        std::optional<int64_t> ParseTicks(std::string text) {
            if (text.empty())
                return std::nullopt;
            double unit = 1;
            const char suffix = static_cast<char>(std::tolower(static_cast<unsigned char>(text.back())));
            if (suffix == 't' || suffix == 's' || suffix == 'd') {
                unit = suffix == 's' ? 20.0 : suffix == 'd' ? 24000.0 : 1.0;
                text.pop_back();
            }
            const auto value = str::ParseDouble(text);
            if (!value || *value < 1 || *value * unit > 10'000'000)
                return std::nullopt;
            return static_cast<int64_t>(*value * unit);
        }

        double Seconds(TickRate::Clock::duration time) {
            return std::chrono::duration<double>(time).count();
        }
    }

    void TickRate::Begin() {
        tickStarted = Clock::now();
        starts.push_back(tickStarted);
        while (starts.size() > 101)
            starts.pop_front();
    }

    bool TickRate::Runs() const {
        return AdvanceWorldTick(paused, frozen, stepsLeft, sprintLeft);
    }

    bool TickRate::Advance() {
        if (!Runs())
            return false;
        if (frozen && stepsLeft > 0)
            stepsLeft--;
        return true;
    }

    std::optional<std::string> TickRate::End(bool advanced) {
        if (!advanced)
            return std::nullopt;
        millis.push_back(Seconds(Clock::now() - tickStarted) * 1000.0);
        if (millis.size() > 100)
            millis.pop_front();
        if (sprintLeft == 0 || --sprintLeft > 0)
            return std::nullopt;
        const double seconds = Seconds(Clock::now() - sprintStarted);
        const auto total = static_cast<double>(sprintTotal);
        char report[160];
        std::snprintf(report, sizeof report,
                      "Sprint completed with %.1f ticks per second, or %.2f ms per tick",
                      seconds > 0 ? total / seconds : 0.0, total > 0 ? seconds * 1000.0 / total : 0.0);
        return report;
    }

    void TickRate::Pause(bool on) {
        if (paused == on)
            return;
        const auto now = Clock::now();
        if (on)
            pausedAt = now;
        else if (sprintLeft > 0)
            sprintStarted += now - pausedAt;
        paused = on;
    }

    std::chrono::nanoseconds TickRate::Delay() const {
        // Do not busy-spin if the host pauses during a /tick sprint or step.
        if (paused)
            return std::chrono::milliseconds(50);
        if (sprintLeft > 0 || (frozen && stepsLeft > 0))
            return std::chrono::nanoseconds(0);
        return std::chrono::nanoseconds(static_cast<int64_t>(1'000'000'000.0 / target));
    }

    double TickRate::PerSecond() const {
        if (starts.size() < 2)
            return 20.0;
        const double span = Seconds(starts.back() - starts.front());
        return span <= 0.0 ? 20.0 : std::min(20.0, static_cast<double>(starts.size() - 1) / span);
    }

    TickRate::Timings TickRate::Measure() const {
        Timings out;
        out.samples = millis.size();
        if (millis.empty())
            return out;
        std::vector<double> sorted(millis.begin(), millis.end());
        std::ranges::sort(sorted);
        const auto count = static_cast<double>(sorted.size());
        const auto percentile = [&](double p) {
            return sorted[std::min(sorted.size() - 1, static_cast<size_t>(p * count))];
        };
        out.average = std::accumulate(sorted.begin(), sorted.end(), 0.0) / count;
        out.p50 = percentile(0.5);
        out.p95 = percentile(0.95);
        out.p99 = percentile(0.99);
        return out;
    }

    std::string TickRate::Describe() const {
        std::string out = sprintLeft > 0 ? "The game is sprinting"
                          : frozen       ? "The game is frozen"
                                         : "The game is running normally";
        char line[200];
        std::snprintf(line, sizeof line, "\nTarget tick rate: %.1f per second.", target);
        out += line;
        if (const Timings t = Measure(); t.samples > 0) {
            std::snprintf(line, sizeof line, "\nAverage time per tick: %.1fms (Target: %.1fms)", t.average,
                          1000.0 / target);
            out += line;
            std::snprintf(line, sizeof line,
                          "\nPercentiles: P50: %.1fms P95: %.1fms P99: %.1fms, sample: %zu", t.p50, t.p95,
                          t.p99, t.samples);
            out += line;
        }
        return out;
    }

    std::string TickRate::Command(const std::string& args) {
        std::istringstream in(args);
        std::string action, argument;
        in >> action >> argument;
        action = str::Lower(action);
        if (action == "query")
            return Describe();
        if (action == "rate") {
            const auto rate = str::ParseDouble(argument);
            if (!rate || *rate < 1.0 || *rate > 10000.0)
                return "§cUsage: /tick rate <1.0 - 10000.0>";
            target = *rate;
            char text[96];
            std::snprintf(text, sizeof text, "Set the target tick rate to %.1f per second", target);
            return text;
        }
        if (action == "freeze") {
            frozen = true;
            return "The game is frozen";
        }
        if (action == "unfreeze") {
            frozen = false;
            stepsLeft = 0;
            return "The game is running normally";
        }
        if (action == "step") {
            if (argument == "stop")
                return std::exchange(stepsLeft, 0) > 0 ? "Stopped tick stepping"
                                                       : "§cNo tick stepping in progress";
            const auto ticks = argument.empty() ? std::optional<int64_t>(1) : ParseTicks(argument);
            if (!ticks)
                return "§cUsage: /tick step [time]";
            if (!frozen)
                return "§cCannot step while the game is running; use /tick freeze first";
            stepsLeft = *ticks;
            return "Stepping " + std::to_string(*ticks) + " tick(s)";
        }
        if (action == "sprint") {
            if (argument == "stop")
                return std::exchange(sprintLeft, 0) > 0 ? "Interrupted the current tick sprint"
                                                        : "§cNo tick sprint in progress";
            const auto ticks = ParseTicks(argument);
            if (!ticks)
                return "§cUsage: /tick sprint <time|stop>";
            sprintLeft = sprintTotal = *ticks;
            sprintStarted = Clock::now();
            return "Sprinting " + std::to_string(*ticks) + " tick(s)";
        }
        return "§cUsage: /tick <query|rate|freeze|unfreeze|step|sprint>";
    }

    void TickRate::NoteLag(std::chrono::milliseconds behind) {
        const auto now = Clock::now();
        if (behind < std::chrono::milliseconds(2000) || now - lastWarned < std::chrono::seconds(15))
            return;
        lastWarned = now;
        const auto tickMs = std::chrono::duration_cast<std::chrono::milliseconds>(Delay()).count();
        LogWarn("perlite", "Can't keep up! Is the server overloaded? Running {}ms or {} ticks behind",
                behind.count(), behind.count() / std::max<int64_t>(1, tickMs));
    }
}
