#pragma once
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <optional>
#include <string>

namespace perlin::server {
    // How fast the game runs: the target rate, /tick freeze, step and sprint, the pause of a
    // private host, and what the last ticks took.
    class TickRate {
    public:
        using Clock = std::chrono::steady_clock;

        struct Timings {
            size_t samples = 0;
            double average = 0, p50 = 0, p95 = 0, p99 = 0;
        };

        explicit TickRate(double target) : target(target) {}

        void Begin();
        // Whether the world moves on at the moment.
        bool Runs() const;
        // The same for this tick. Uses up a step of /tick step.
        bool Advance();
        // Ends a tick; the report of a sprint that finished with it.
        std::optional<std::string> End(bool advanced);

        void Pause(bool on);
        bool Paused() const {
            return paused;
        }
        std::chrono::nanoseconds Delay() const;
        double Target() const {
            return target;
        }
        bool Frozen() const {
            return frozen;
        }
        double PerSecond() const;
        Timings Measure() const;
        // Runs the arguments of /tick and answers.
        std::string Command(const std::string& args);
        // Warns, at most every 15 seconds, when the ticks have fallen behind.
        void NoteLag(std::chrono::milliseconds behind);

    private:
        std::string Describe() const;

        double target;
        bool frozen = false, paused = false;
        Clock::time_point pausedAt;
        int64_t stepsLeft = 0, sprintLeft = 0, sprintTotal = 0;
        Clock::time_point sprintStarted, tickStarted, lastWarned;
        std::deque<Clock::time_point> starts;
        std::deque<double> millis;
    };
}
