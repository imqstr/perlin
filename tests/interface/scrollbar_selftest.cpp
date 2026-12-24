#include "client/ui/Scrollbar.hpp"

#include <gtest/gtest.h>
#include <cmath>
#include <cstdio>

using namespace perlin;

class ScrollbarTest : public testing::Test {
protected:
    const ui::Scrollbar bar = ui::MakeScrollbar(400, 40, 200, 800, 0, 600);
};

TEST_F(ScrollbarTest, ThumbShowsTheVisibleShare) {
    EXPECT_NEAR(bar.thumbH, 50.0f, 0.01f) << "the thumb shows the visible share of the list";
    EXPECT_NEAR(bar.thumbY, 40.0f, 0.01f) << "an unscrolled list puts the thumb at the top";
    EXPECT_TRUE(bar.Contains(403, 100)) << "a press on the track is inside the bar";
    EXPECT_FALSE(bar.Contains(399, 100)) << "presses beside the track miss the bar";
    EXPECT_FALSE(bar.Contains(406, 100));
    EXPECT_FALSE(bar.Contains(403, 39)) << "presses above and below the track miss the bar";
    EXPECT_FALSE(bar.Contains(403, 240));
}

TEST_F(ScrollbarTest, DraggingScrolls) {
    const float grab = bar.Grab(50);
    EXPECT_NEAR(grab, 10.0f, 0.01f) << "pressing the thumb holds it where it was pressed";
    EXPECT_NEAR(bar.ScrollFor(50, grab), 0.0f, 0.01f) << "pressing the thumb does not move the list";
    EXPECT_NEAR(bar.ScrollFor(125, grab), 300.0f, 0.01f) << "dragging the thumb halfway scrolls halfway";
    EXPECT_NEAR(bar.ScrollFor(500, grab), 600.0f, 0.01f) << "dragging past the end stops at the bottom";
    EXPECT_NEAR(bar.ScrollFor(-100, grab), 0.0f, 0.01f) << "dragging past the start stops at the top";

    const float trackGrab = bar.Grab(140);
    EXPECT_NEAR(trackGrab, 25.0f, 0.01f) << "pressing the track grabs the middle of the thumb";
    EXPECT_NEAR(bar.ScrollFor(140, trackGrab), 300.0f, 0.01f)
        << "pressing the track moves the thumb to the pointer";
}

TEST_F(ScrollbarTest, ScrolledThumb) {
    const ui::Scrollbar scrolled = ui::MakeScrollbar(400, 40, 200, 800, 300, 600);
    EXPECT_NEAR(scrolled.thumbY, 115.0f, 0.01f) << "the thumb follows the scroll position";
    EXPECT_NEAR(scrolled.ScrollFor(130, scrolled.Grab(130)), 300.0f, 0.01f)
        << "grabbing a scrolled thumb keeps the list in place";
}

TEST_F(ScrollbarTest, ShortAndLongLists) {
    const ui::Scrollbar idle = ui::MakeScrollbar(400, 40, 200, 150, 0, 0);
    EXPECT_FALSE(idle.Contains(403, 100)) << "a list that fits has no bar to press";
    EXPECT_NEAR(idle.ScrollFor(200, 0), 0.0f, 0.01f) << "a list that fits never scrolls";

    const ui::Scrollbar tiny = ui::MakeScrollbar(400, 40, 200, 100000, 0, 99800);
    EXPECT_NEAR(tiny.thumbH, 16.0f, 0.01f) << "a very long list keeps a thumb large enough to grab";
}

TEST_F(ScrollbarTest, DragFollowsThePointer) {
    const ui::Scrollbar idle = ui::MakeScrollbar(400, 40, 200, 150, 0, 0);

    ui::ScrollbarDrag drag;
    float scroll = 0;
    EXPECT_TRUE(drag.Update(bar, 403, 50, true, true, scroll)) << "thumb captured without jumping";
    EXPECT_NEAR(scroll, 0, 0.01f);
    EXPECT_TRUE(drag.Update(bar, -200, 125, false, true, scroll)) << "drag continues outside track";
    EXPECT_NEAR(scroll, 300, 0.01f);
    EXPECT_TRUE(drag.Update(bar, 500, 500, false, true, scroll)) << "drag clamps at end";
    EXPECT_NEAR(scroll, 600, 0.01f);
    EXPECT_TRUE(drag.Update(bar, 200, 20, false, false, scroll)) << "release consumed without jumping";
    EXPECT_NEAR(scroll, 600, 0.01f);
    EXPECT_FALSE(drag.Update(bar, 200, 20, false, false, scroll)) << "next click is not captured";
    EXPECT_TRUE(drag.Update(bar, 403, 140, true, true, scroll)) << "track press jumps to pointer";
    EXPECT_NEAR(scroll, 300, 0.01f);
    EXPECT_TRUE(drag.Update(idle, 500, 500, false, true, scroll))
        << "capture retained when content disappears";
    EXPECT_TRUE(drag.Update(idle, 500, 500, false, false, scroll))
        << "release consumed even when content disappeared";
    int rows = 0;
    const auto rowBar = ui::MakeScrollbar(5, 0, 100, 500, 0, 20);
    EXPECT_TRUE(drag.Update(rowBar, 6, 50, true, true, rows)) << "integer row scrollbar tracks correctly";
    EXPECT_EQ(rows, 10);
}

TEST_F(ScrollbarTest, ChatHistoryStartsAtTheBottom) {
    ui::ScrollbarDrag drag;
    drag.Reset();
    const auto chat = ui::ChatHistoryScrollbar(100, 10, 0, 9, 1, 200);
    EXPECT_NEAR(chat.thumbY + chat.thumbH, 200, 0.01f) << "newest chat is at the bottom";
    const auto oldChat = ui::ChatHistoryScrollbar(100, 10, 90, 9, 1, 200);
    EXPECT_NEAR(oldChat.thumbY, oldChat.top, 0.01f) << "oldest chat is at the top";
}
