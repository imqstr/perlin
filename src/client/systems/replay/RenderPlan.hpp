#pragma once
#include <optional>
#include <string>
#include <vector>

#include "client/systems/replay/ExportConfig.hpp"
#include "client/systems/replay/Timeline.hpp"

namespace perlin::replay {
    // One video of a render plan. The timeline holds its camera, speed and time of day.
    struct RenderShot {
        std::string name;
        double startMs = 0, endMs = 0;
        Timeline timeline;
    };

    // Everything an unattended export needs, from the file given to --export-config.
    struct RenderPlan {
        std::string replay;                // empty: named on the command line
        std::optional<std::string> shader; // empty string: the built-in shaders
        std::optional<int> renderDistance;
        ExportConfig output;
        std::vector<RenderShot> shots; // empty: a single export of the output's own range
    };

    // On failure `error` says which setting is wrong and where. See docs/HEADLESS.md for the format.
    bool ParseRenderPlan(const std::string& text, RenderPlan& plan, std::string& error);
}
