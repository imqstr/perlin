#pragma once

#include "world/level/block/BlockPalette.hpp"

#include <string>
#include <utility>
#include <vector>

namespace perlin::mods {
    // The mod API represents boolean states as words, unlike numeric palette lookups.
    inline std::string BlockStateText(const BlockPalette::StateValue& state) {
        if (state.kind == BlockPalette::StateValue::String)
            return state.s;
        if (state.kind == BlockPalette::StateValue::Bool)
            return state.i ? "true" : "false";
        return std::to_string(state.i);
    }

    inline bool MatchesBlockState(const std::vector<std::pair<std::string, BlockPalette::StateValue>>& states,
                                  const std::string& key, const std::string& expected) {
        // For repeated keys the last occurrence determines the result.
        bool matches = false;
        for (const auto& [name, state] : states) {
            if (name == key)
                matches = BlockStateText(state) == expected;
        }
        return matches;
    }
}
