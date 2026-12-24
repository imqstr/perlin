#pragma once

#include <chrono>
#include <optional>

namespace perlin::bedrock {
    class SpearRecoil {
    public:
        using Time = std::chrono::steady_clock::time_point;

        void Hit(Time now) {
            if (next && now >= *next) {
                start = next;
                next.reset();
            }
            if (!start || now < *start || now >= *start + duration) {
                start = now;
                next.reset();
            } else if (now >= *start + duration - hitWindow) {
                next = *start + duration;
            }
        }

        float Age(Time now) const {
            const auto& active = next && now >= *next ? next : start;
            if (!active || now < *active || now >= *active + duration)
                return -1.0f;
            return std::chrono::duration<float>(now - *active).count();
        }

    private:
        static constexpr auto duration = std::chrono::milliseconds(500);
        static constexpr auto hitWindow = std::chrono::milliseconds(250);
        std::optional<Time> start, next;
    };
}
