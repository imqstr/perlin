#pragma once

#include "client/systems/model/EntityTracker.hpp"
#include "client/systems/resources/SkinLoader.hpp"

#include <optional>

namespace perlin::entity {
    // The part of a skin that first-person arms read, in the stock 64x64 layout. A custom rig keeps it when
    // its arms use the stock boxes, whatever it adds elsewhere in a larger texture. Null when they do not.
    std::optional<LoadedSkin> ArmSkin(const SkinData& skin);
}
