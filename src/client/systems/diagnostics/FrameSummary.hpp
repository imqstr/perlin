#pragma once
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace perlin::frame {
    // One piece of work with a name that lives as long as the program.
    struct NamedWork {
        std::string_view name;
        double ms = 0;
    };

    // Says in a few lines of perlin.log what the frames spend their time on.
    class FrameSummary {
    public:
        explicit FrameSummary(std::span<const char* const> stages) : stages(stages), total(stages.size()) {}

        // `own` is the time of every stage without the stages inside it. Answers with a line for a frame that
        // took far longer than the ones before, for two of them until the next Take. `detail` ends that line.
        std::optional<std::string> Add(double frameMs, std::span<const double> own, NamedWork longest = {},
                                       std::string_view detail = {});
        // The slow frames and the average frame since the last call.
        std::string Take();

    private:
        std::string Parts(double frameMs, std::span<const double> own, int digits) const;

        std::span<const char* const> stages;
        std::vector<double> total;
        double totalMs = 0, worstMs = 0, usualMs = 0;
        std::string worst;
        int frames = 0, slow = 0, lines = 0;
    };
}
