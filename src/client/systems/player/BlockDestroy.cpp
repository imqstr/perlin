#include "client/systems/player/BlockDestroy.hpp"

#include "util/Resources.hpp"
#include "util/ResourcePaths.hpp"
#include "world/item/Items.hpp"
#include "world/level/block/BlockDefinition.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <unordered_map>

namespace perlin::destroy {
    namespace {
        const std::unordered_map<std::string, BlockInfo>& Table() {
            static const std::unordered_map<std::string, BlockInfo> table = [] {
                std::unordered_map<std::string, BlockInfo> out;
                std::string text;
                if (!resources::Read(resources::path::kBlockDestroy, text))
                    return out;
                size_t pos = 0;
                while (pos < text.size()) {
                    size_t end = text.find('\n', pos);
                    if (end == std::string::npos)
                        end = text.size();
                    const std::string line = text.substr(pos, end - pos);
                    pos = end + 1;
                    if (line.empty() || line[0] == '#')
                        continue;
                    size_t a = line.find('\t'), b = line.find('\t', a + 1), c = line.find('\t', b + 1);
                    if (a == std::string::npos || b == std::string::npos || c == std::string::npos)
                        continue;
                    BlockInfo info;
                    info.known = true;
                    info.hardness = std::strtof(line.substr(a + 1, b - a - 1).c_str(), nullptr);
                    const std::string tool = line.substr(b + 1, c - b - 1);
                    info.tool = tool == "pickaxe"  ? 1
                                : tool == "axe"    ? 2
                                : tool == "shovel" ? 3
                                : tool == "hoe"    ? 4
                                : tool == "shears" ? 5
                                : tool == "sword"  ? 6
                                                   : 0;
                    info.harvestLevel = std::atoi(line.substr(c + 1).c_str());
                    out[line.substr(0, a)] = info;
                }
                return out;
            }();
            return table;
        }

        struct ToolTier {
            float speed = 1.0f;
            int level = 0;
        };

        ToolTier Tier(items::Material material) {
            switch (material) {
            case items::Material::Wooden:
                return {2.0f, 1};
            case items::Material::Stone:
                return {4.0f, 2};
            case items::Material::Copper:
                return {5.0f, 2};
            case items::Material::Iron:
                return {6.0f, 3};
            case items::Material::Golden:
                return {12.0f, 1};
            case items::Material::Diamond:
                return {8.0f, 4};
            case items::Material::Netherite:
                return {9.0f, 5};
            default:
                return {};
            }
        }
    }

    BlockInfo Lookup(const std::string& blockName, std::optional<float> customHardness) {
        if (customHardness)
            return {.known = true, .hardness = *customHardness};
        std::string n = blockName;
        if (n.starts_with("minecraft:"))
            n.erase(0, 10);
        const auto& t = Table();
        if (const auto it = t.find(n); it != t.end())
            return it->second;
        return {};
    }

    float ProgressPerTick(const BlockInfo& block, const Conditions& c) {
        if (block.hardness < 0.0f)
            return 0.0f;
        if (c.creative || block.hardness == 0.0f)
            return 1.0f;
        using items::ToolKind;
        const ToolKind heldTool = items::toolKind(c.heldItem);
        const bool rightTool = static_cast<int>(heldTool) == block.tool;
        const ToolTier tier = Tier(items::find(c.heldItem).material);
        float used = 1.0f;
        if (rightTool && heldTool == ToolKind::Shears)
            used = 5.0f;
        else if (rightTool && heldTool == ToolKind::Sword)
            used = 15.0f;
        else if (rightTool && heldTool != ToolKind::None)
            used = tier.speed;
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
        const bool canHarvest =
            block.harvestLevel == 0 || (heldTool == ToolKind::Pickaxe && tier.level >= block.harvestLevel);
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
