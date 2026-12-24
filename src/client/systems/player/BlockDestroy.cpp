#include "client/systems/player/BlockDestroy.hpp"

#include "world/item/Items.hpp"
#include "world/level/block/BlockData.hpp"
#include "world/level/block/BlockDefinition.hpp"
#include "world/level/block/Harvest.hpp"

#include <algorithm>
#include <cmath>

namespace perlin::destroy {
    BlockInfo Lookup(const std::string& blockName, std::optional<float> customHardness) {
        if (customHardness)
            return {.known = true, .hardness = *customHardness};
        LoadBlockData();
        const auto* harvest = blocks::FindHarvest(blockName);
        return harvest ? BlockInfo{true, harvest->hardness, harvest->tool, harvest->level} : BlockInfo{};
    }

    float ProgressPerTick(const BlockInfo& block, const Conditions& c) {
        if (block.hardness < 0.0f)
            return 0.0f;
        if (c.creative || block.hardness == 0.0f)
            return 1.0f;
        using items::ToolKind;
        const ToolKind heldTool = items::toolKind(c.heldItem);
        const bool rightTool = heldTool == block.tool;
        const items::Material material = items::find(c.heldItem).material;
        float used = 1.0f;
        if (rightTool && heldTool == ToolKind::Shears)
            used = 5.0f;
        else if (rightTool && heldTool == ToolKind::Sword)
            used = 15.0f;
        else if (rightTool && heldTool != ToolKind::None)
            used = items::toolSpeed(material);
        if (used > 1.0f && c.efficiency > 0)
            used += static_cast<float>(c.efficiency * c.efficiency + 1);

        if (c.haste > 0)
            used *= (1.0f + 0.2f * static_cast<float>(c.haste)) *
                    static_cast<float>(std::pow(1.2, static_cast<double>(c.haste)));
        if (c.miningFatigue > 0)
            used *= static_cast<float>(std::pow(0.3, static_cast<double>(c.miningFatigue))) *
                    static_cast<float>(std::pow(0.7, static_cast<double>(c.miningFatigue)));
        if (c.inWater)
            used /= 5.0f;
        if (!c.onGround)
            used /= 5.0f;
        const bool canHarvest = block.harvestLevel == 0 || (heldTool == ToolKind::Pickaxe &&
                                                            items::toolTier(material) >= block.harvestLevel);
        return used / block.hardness / (canHarvest ? 30.0f : 100.0f);
    }
}

namespace perlin::destroy {
    bool NeedsSupportBelow(std::string_view blockName) {
        return blocks::find(blockName).needsSupportBelow;
    }

    bool BreaksWholeStack(std::string_view blockName) {
        return blocks::find(blockName).breaksWholeStack;
    }
}
