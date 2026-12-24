#include "client/systems/multiplayer/RecipeUnlocks.hpp"

#include <gtest/gtest.h>
#include <cstdio>
#include <set>

TEST(RecipeUnlocks, FollowTheServerLists) {

    perlin::recipes::Unlocks state;
    std::set<std::string> known{"recipe:a", "recipe:b", "recipe:c"};
    const auto exists = [&](const std::string& id) {
        return known.contains(id);
    };
    EXPECT_TRUE(state.Allows("recipe:a", false))
        << "absent unlock component keeps pre-packet recipe visibility";
    state.Apply(99, {"recipe:a"}, exists);
    EXPECT_TRUE(state.Allows("recipe:c", false))
        << "unknown packet action does not establish recipe knowledge";
    state.Apply(0, {"recipe:a"}, exists);
    EXPECT_FALSE(state.Allows("recipe:a", false))
        << "Empty establishes a component without adding its recipe list";
    state.Apply(1, {"recipe:a", "recipe:a", "recipe:missing"}, exists);
    EXPECT_TRUE(state.Allows("recipe:a", false)) << "initial unlocks include only listed known recipe IDs";
    EXPECT_FALSE(state.Allows("recipe:b", false));
    known.insert("recipe:missing");
    EXPECT_FALSE(state.Allows("recipe:missing", false))
        << "an unrecognized ID is not deferred for a future registry";
    state.Apply(1, {"recipe:b"}, exists);
    EXPECT_TRUE(state.Allows("recipe:a", false))
        << "successive initial lists add knowledge rather than replacing it";
    EXPECT_TRUE(state.Allows("recipe:b", false));
    state.Apply(2, {"recipe:c"}, exists);
    EXPECT_TRUE(state.Allows("recipe:a", false)) << "new unlocks add to existing knowledge";
    EXPECT_TRUE(state.Allows("recipe:c", false));
    state.Apply(3, {"recipe:a", "recipe:absent"}, exists);
    EXPECT_FALSE(state.Allows("recipe:a", false)) << "remove revokes only the specified IDs";
    EXPECT_TRUE(state.Allows("recipe:b", false));
    EXPECT_TRUE(state.Allows("recipe:a", true))
        << "AlwaysUnlocked context bypasses the server membership set";
    state.Apply(4, {}, exists);
    EXPECT_FALSE(state.Allows("recipe:b", false))
        << "remove-all clears membership but preserves unconditional recipes";
    EXPECT_FALSE(state.Allows("recipe:c", false));
    EXPECT_TRUE(state.Allows("recipe:a", true));
    state.Clear();
    EXPECT_TRUE(state.Allows("recipe:b", false))
        << "session reset removes prior recipe knowledge and presence";
}
