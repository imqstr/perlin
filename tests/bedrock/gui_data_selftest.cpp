#include "client/systems/multiplayer/GuiDataState.hpp"

#include <gtest/gtest.h>

TEST(GuiData, NoticeIsConsumedOnce) {
    perlin::GuiDataState state;
    perlin::GuiDataState::Notice notice;
    EXPECT_FALSE(state.TakeNotice(notice)) << "initial state has no notice";
    EXPECT_EQ(state.GetFlash().slot, -1) << "initial state has no flash slot";
    const auto time = perlin::GuiDataState::Clock::time_point{} + std::chrono::seconds(5);
    state.Pick("old", "old effect", 1, time);
    state.Pick("new", "new effect", 8, time + std::chrono::seconds(1));
    EXPECT_TRUE(state.TakeNotice(notice)) << "a second packet replaces an unconsumed popup";
    EXPECT_EQ(notice.name, "new");
    EXPECT_EQ(notice.effects, "new effect");
    EXPECT_FALSE(state.TakeNotice(notice)) << "a popup is consumed once";
    EXPECT_EQ(state.GetFlash().slot, 8) << "consuming the popup preserves independent flash state";
    EXPECT_EQ(state.GetFlash().at, time + std::chrono::seconds(1));
}

TEST(GuiData, NoticesExpire) {
    perlin::GuiDataState state;
    perlin::GuiDataState::Notice notice;
    const auto time = perlin::GuiDataState::Clock::time_point{} + std::chrono::seconds(5);
    state.Pick("edge", "", -3, time);
    for (int i = 0; i < 40; ++i)
        state.Tick();
    EXPECT_TRUE(state.TakeNotice(notice))
        << "single-precision reference age is still below two after 40 ticks";
    EXPECT_EQ(state.GetFlash().slot, -3) << "producer preserves the signed slot without selecting it";
    state.Pick("expired", "", 100, time);
    for (int i = 0; i < 41; ++i)
        state.Tick();
    EXPECT_FALSE(state.TakeNotice(notice)) << "an unread popup expires at the reference age boundary";
}

TEST(GuiData, EmptyTitleIsStillANotice) {
    perlin::GuiDataState state;
    perlin::GuiDataState::Notice notice;
    const auto time = perlin::GuiDataState::Clock::time_point{} + std::chrono::seconds(5);
    state.Pick("", "effects only", 0, time);
    EXPECT_TRUE(state.TakeNotice(notice)) << "an empty title does not suppress a new notice";
    EXPECT_TRUE(notice.name.empty());
    EXPECT_EQ(notice.effects, "effects only");
    state.Clear();
    EXPECT_FALSE(state.TakeNotice(notice)) << "reset clears both notice and flash state";
    EXPECT_EQ(state.GetFlash().slot, -1);
    EXPECT_EQ(state.GetFlash().at, perlin::GuiDataState::Clock::time_point{});
}
