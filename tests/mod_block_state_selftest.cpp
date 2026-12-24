#include "client/features/mods/ModBlockState.hpp"

#include <gtest/gtest.h>
#include <cstdint>
#include <limits>
#include <string>
#include <utility>
#include <vector>

TEST(ModBlockState, TextAndMatching) {
    using State = perlin::BlockPalette::StateValue;
    using perlin::mods::BlockStateText;
    using perlin::mods::MatchesBlockState;

    EXPECT_EQ(BlockStateText({State::Bool, 0, {}}), "false") << "Unexpected mod block state representation";
    EXPECT_EQ(BlockStateText({State::Bool, -1, {}}), "true");
    EXPECT_EQ(BlockStateText({State::Int, std::numeric_limits<int32_t>::min(), {}}), "-2147483648");
    EXPECT_EQ(BlockStateText({State::String, 1, "001"}), "001");

    const std::vector<std::pair<std::string, State>> states{
        {"open", {State::Bool, 1, {}}},
        {"label", {State::String, 0, ""}},
        {"open", {State::Bool, 0, {}}},
    };
    EXPECT_FALSE(MatchesBlockState(states, "open", "true")) << "Unexpected mod block query match";
    EXPECT_TRUE(MatchesBlockState(states, "open", "false"));
    EXPECT_FALSE(MatchesBlockState(states, "open", "0"));
    EXPECT_FALSE(MatchesBlockState(states, "absent", ""));
    EXPECT_TRUE(MatchesBlockState(states, "label", ""));
}
