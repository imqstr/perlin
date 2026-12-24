#pragma once
#include "world/item/ItemDefinition.hpp"

#include <optional>
#include <string>
#include <string_view>

namespace perlin::destroy {
    struct BlockInfo {
        bool known = false;
        float hardness = 1.5f;
        items::ToolKind tool = items::ToolKind::None;
        int harvestLevel = 0;
    };
    BlockInfo Lookup(const std::string& blockName, std::optional<float> customHardness = std::nullopt);

    bool NeedsSupportBelow(std::string_view blockName);
    bool BreaksWholeStack(std::string_view blockName);

    struct Conditions {
        std::string heldItem;
        bool onGround = true;
        bool inWater = false;
        bool creative = false;

        int haste = 0, miningFatigue = 0;
        int efficiency = 0;
    };
    float ProgressPerTick(const BlockInfo& block, const Conditions& c);
}
