#include "client/systems/multiplayer/SessionPolicy.hpp"

#include <gtest/gtest.h>

using namespace perlin::session;
TEST(JoinRecovery, RetriesOnlyTheRightFailures) {
    constexpr auto failure = "\xc2\xa7"
                             "cError handling login";
    for (bool transfer : {false, true}) {
        EXPECT_EQ(RecoverJoin(true, false, transfer, false, 0, failure, true, false),
                  JoinRecovery::UncachedLogin);
        EXPECT_EQ(RecoverJoin(true, false, transfer, true, -1, "timed out", false, false),
                  JoinRecovery::Transport);
        for (auto msg :
             {"Please keep your CPS under 20", "Error handling login: banned", "Outdated client", ""})
            EXPECT_EQ(RecoverJoin(true, false, transfer, false, 0, msg, true, false), JoinRecovery::None);
        EXPECT_EQ(RecoverJoin(true, false, transfer, false, 0, failure, false, false), JoinRecovery::None);
        EXPECT_EQ(RecoverJoin(true, false, transfer, false, 0, failure, true, true), JoinRecovery::None);
        EXPECT_EQ(RecoverJoin(true, false, transfer, false, 46, failure, true, false), JoinRecovery::None);
        EXPECT_EQ(RecoverJoin(false, false, transfer, true, -1, "", false, false), JoinRecovery::None);
        EXPECT_EQ(RecoverJoin(false, true, transfer, false, 0, failure, true, false), JoinRecovery::None);
        EXPECT_EQ(RecoverJoin(false, true, transfer, true, -1, "", false, false),
                  (transfer ? JoinRecovery::None : JoinRecovery::Transport));
    }
}
