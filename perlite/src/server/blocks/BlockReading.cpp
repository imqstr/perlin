#include "server/blocks/BlockReading.hpp"

#include "world/level/levelgen/bedrock/BlockTraits.hpp"

#include <algorithm>

namespace perlin::server {
    std::optional<int> BlockReading(uint16_t block) {
        const auto& all = bedrock::Blocks::Get();
        const std::string& name = all.NameOf(block);
        if (name.ends_with("copper_bulb"))
            return all.Flag(block, "lit") ? 15 : 0;
        if (name == "minecraft:composter")
            return std::clamp(all.Int(block, "composter_fill_level").value_or(0), 0, 8);
        if (name == "minecraft:cake")
            return std::clamp(14 - 2 * all.Int(block, "bite_counter").value_or(0), 0, 14);
        if (name == "minecraft:cauldron")
            return std::clamp((all.Int(block, "fill_level").value_or(0) + 1) / 2, 0, 3);
        return std::nullopt;
    }
}
