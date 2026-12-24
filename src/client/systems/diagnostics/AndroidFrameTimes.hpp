#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>

namespace perlin::diagnostics {
    // Wall-clock observations on the render thread, never GPU timestamp queries.
    // Keep the stages of one actual slow frame together, not unrelated maxima.
    struct AndroidFrameTimes {
        struct Sample {
            double frame, acquire, selection, entities, hud, submit, present;
        };

        uint32_t count = 0;
        Sample sum{}, worst{};

        void Add(Sample s) {
            ++count;
            sum.frame += s.frame;
            sum.acquire += s.acquire;
            sum.selection += s.selection;
            sum.entities += s.entities;
            sum.hud += s.hud;
            sum.submit += s.submit;
            sum.present += s.present;
            if (s.frame > worst.frame)
                worst = s;
        }

        std::array<char, 320> Report() const {
            std::array<char, 320> line{};
            if (count)
                std::snprintf(
                    line.data(), line.size(),
                    "Android F3 submitted=%u ms frame/acquire/selection/entities/hud/submit/present "
                    "avg=%.3f/%.3f/%.3f/%.3f/%.3f/%.3f/%.3f slowest=%.3f/%.3f/%.3f/%.3f/%.3f/%.3f/%.3f",
                    count, sum.frame / count, sum.acquire / count, sum.selection / count,
                    sum.entities / count, sum.hud / count, sum.submit / count, sum.present / count,
                    worst.frame, worst.acquire, worst.selection, worst.entities, worst.hud, worst.submit,
                    worst.present);
            return line;
        }
    };
}
