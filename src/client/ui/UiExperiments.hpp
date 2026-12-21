#pragma once
#include "util/Env.hpp"

namespace perlin::ui {
    inline bool UiExperiments() {
        static const bool enabled = [] {
            const char* value = PERLIN_ENV("PERLIN_UI_EXPERIMENTS");
            return value && value[0] == '1' && !value[1];
        }();
        return enabled;
    }
}
