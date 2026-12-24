#pragma once
#include "client/screen/screens/pause/options/OptionsModel.hpp"
#include "client/systems/resources/PackInfo.hpp"

#include <cstdint>
#include <functional>

namespace perlin::ui {
    class McFont;
}

namespace perlin::screen {
    // The settings page of one pack. `changed` hears whether the pack has to open again.
    void AddPackSettings(OptionsModel& m, const PackMeta& meta, PackChoices& choices, const ui::McFont& font,
                         uint64_t memoryBytes, const std::function<void(bool)>& changed);
}
