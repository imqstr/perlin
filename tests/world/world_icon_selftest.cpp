#include "client/application/WorldIconCapture.hpp"
#include "util/JsonText.hpp"

#include <gtest/gtest.h>
#include <chrono>

TEST(WorldIcon, IsTakenOncePerWorld) {
    using namespace std::chrono_literals;
    const auto start = std::chrono::steady_clock::time_point{};
    for (bool initial : {true, false}) {
        bool hud = initial;
        perlin::WorldIconCapture capture;
        capture.Start(hud);
        ASSERT_FALSE(capture.Advance(start, true, false, hud));
        ASSERT_FALSE(capture.Advance(start + 3s, false, false, hud));
        ASSERT_FALSE(capture.Advance(start + 4s, true, false, hud));
        ASSERT_FALSE(capture.Advance(start + 8s, true, true, hud));
        ASSERT_EQ(hud, initial);
        for (int frame = 0; frame < 3; ++frame) {
            ASSERT_FALSE(capture.Advance(start + 9s, true, false, hud));
            ASSERT_FALSE(hud);
        }
        ASSERT_TRUE(capture.Advance(start + 9s, true, false, hud));
        ASSERT_FALSE(hud);
        ASSERT_FALSE(capture.Advance(start + 9s, true, false, hud));
        ASSERT_EQ(hud, initial);
        ASSERT_FALSE(capture.Active());
        capture.Start(hud);
        ASSERT_FALSE(capture.Advance(start, true, false, hud));
        ASSERT_FALSE(capture.Advance(start + 4s, true, false, hud));
        capture.Cancel(hud);
        ASSERT_EQ(hud, initial);
        ASSERT_FALSE(capture.Active());
    }
}

TEST(WorldIcon, QuotesItsPath) {
    using namespace std::chrono_literals;
    EXPECT_EQ(perlin::json::Quote("a\n\"b"), R"("a\n\"b")");
}
