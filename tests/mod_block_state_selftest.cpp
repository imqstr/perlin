#include "client/features/mods/ModBlockState.hpp"

#include <cstdint>
#include <iostream>
#include <limits>
#include <string>
#include <utility>
#include <vector>

int main() {
    using State = perlin::BlockPalette::StateValue;
    using perlin::mods::BlockStateText;
    using perlin::mods::MatchesBlockState;

    if (BlockStateText({State::Bool, 0, {}}) != "false" || BlockStateText({State::Bool, -1, {}}) != "true" ||
        BlockStateText({State::Int, std::numeric_limits<int32_t>::min(), {}}) != "-2147483648" ||
        BlockStateText({State::String, 1, "001"}) != "001") {
        std::cerr << "Unexpected mod block state representation\n";
        return 1;
    }

    const std::vector<std::pair<std::string, State>> states{
        {"open", {State::Bool, 1, {}}},
        {"label", {State::String, 0, ""}},
        {"open", {State::Bool, 0, {}}},
    };
    if (MatchesBlockState(states, "open", "true") || !MatchesBlockState(states, "open", "false") ||
        MatchesBlockState(states, "open", "0") || MatchesBlockState(states, "absent", "") ||
        !MatchesBlockState(states, "label", "")) {
        std::cerr << "Unexpected mod block query match\n";
        return 1;
    }
}
