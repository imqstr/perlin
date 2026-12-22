#pragma once
#include "client/systems/model/PauseNavigation.hpp"
#include <string>

namespace perlin::mods {
    struct UiRequest {
        int openView = pause_view::kNoRequest;
        int openPage = options_page::kMain;
        std::string settingsFor;
    };
}
