#pragma once

#include "client/systems/attachable/BonePattern.hpp"
#include <string_view>

namespace perlin::entity::policy {
    constexpr bool ArmorCoversSkinLayer(std::string_view bone, bool helmet, bool chestplate, bool leggings,
                                        bool boots) {
        if (bone == "hat")
            return helmet;
        if (bone == "leftsleeve" || bone == "rightsleeve")
            return chestplate;
        if (bone == "jacket")
            return chestplate || leggings;
        if (bone == "leftpants" || bone == "rightpants")
            return leggings || boots;
        return false;
    }
    inline bool ClassicName(std::string_view name) {
        return name.empty() || name == "geometry.humanoid.custom" || name == "geometry.humanoid.customSlim";
    }
}
