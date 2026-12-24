#include "client/screen/Screen.hpp"
#include "client/ui/Notifications.hpp"
#include "client/ui/StartupScreen.hpp"
#include <gtest/gtest.h>
#include <array>
#include <chrono>
#include <cstdlib>
#include <string_view>

TEST(Notification, CardsFitEveryScreen) {
    using namespace std::chrono_literals;
    using namespace perlin::ui;
    const auto* flag = std::getenv("PERLIN_UI_EXPERIMENTS");
    EXPECT_EQ(UiExperiments(), (flag && std::string_view(flag) == "1"));
    Notifications custom;
    const auto start = Notifications::Clock::time_point{};
    custom.Push("Title", "Body");
    EXPECT_TRUE(custom.Tick(start, {}, true, 10000).card);
    EXPECT_EQ(custom.Tick(start + 5s, {}, true, 10000).remaining, .5f);
    EXPECT_FALSE(custom.Tick(start + 10s, {}, true, 10000).card);
    for (auto [w, h] :
         {std::pair{948, 490}, std::pair{1920, 1080}, std::pair{96, 64}, std::pair{320, 180},
          std::pair{720, 1280}, std::pair{1365, 767}, std::pair{3840, 2160}, std::pair{1280, 720}}) {
        const int scale = JavaGuiScale(w, h, 0);
        std::array<int, 2> previous{};
        for (int i = 0; i <= int(StartupStage::Ready); ++i) {
            std::array<int, 2> fills{};
            int tracks = 0, gradients = 0;
            StartupScreen(w, h, StartupStage(i), [&](StartupRect r, uint32_t top, uint32_t bottom) {
                EXPECT_GE(r.x, 0);
                EXPECT_GE(r.y, 0);
                EXPECT_LE(r.x + r.w, w);
                EXPECT_LE(r.y + r.h, h);
                if (top != bottom) {
                    EXPECT_EQ(top, 0x1d2230);
                    EXPECT_EQ(bottom, 0x101116);
                    EXPECT_EQ(r.w, w);
                    EXPECT_EQ(r.h, h);
                    ++gradients;
                } else if (top == 0x05060a) {
                    EXPECT_EQ(r.h, 5 * scale);
                    if (w == 1280) {
                        EXPECT_EQ(r.w, 720);
                        EXPECT_EQ(r.y, 318 + tracks * 126);
                    }
                    ++tracks;
                } else if (top == 0x62d26a) {
                    EXPECT_GT(tracks, 0);
                    EXPECT_LE(tracks, 2);
                    EXPECT_EQ(r.h, 3 * scale);
                    fills[tracks - 1] = r.w;
                }
            });
            EXPECT_EQ(gradients, 1);
            EXPECT_EQ(tracks, (w == 96 ? 1 : 2));
            for (int n = 0; n < tracks; ++n) {
                EXPECT_GE(fills[n], previous[n]);
                if (i == int(StartupStage::Ready))
                    EXPECT_EQ(fills[n], (std::min(240, w / scale - 40) - 2) * scale);
            }
            if (i <= int(StartupStage::Screens))
                EXPECT_FALSE(fills[1]);
            previous = fills;
        }
    }
}

TEST(Notification, QueueAndTimers) {
    using namespace std::chrono_literals;
    using namespace perlin::ui;
    Notifications q;
    const Notifications::Clock::time_point t{};
    EXPECT_FALSE(q.Tick(t).card);
    q.Push("Older server", "A", NoticeKind::Warning);
    q.Push("Second server message", "B");
    auto initial = q.Tick(t);
    ASSERT_TRUE(initial.card);
    EXPECT_EQ(initial.offset, 1);
    EXPECT_EQ(initial.remaining, 1);
    EXPECT_EQ(q.Tick(t + 120ms).offset, 0.125f);
    EXPECT_EQ(q.Tick(t + 240ms).offset, 0);
    EXPECT_EQ(q.Tick(t + 2500ms).remaining, 0.5f);
    EXPECT_EQ(q.Tick(t + 4s).card->serial, initial.card->serial);
    EXPECT_EQ(q.Tick(t + 4915ms).offset, 0.125f);
    auto next = q.Tick(t + 5s);
    EXPECT_EQ(next.card->title, "Second server message");
    EXPECT_EQ(next.remaining, 1);
    q.Push("Drop", "server");
    EXPECT_EQ(q.Tick(t + 7500ms).remaining, .5f);
    q.ResetServer();
    EXPECT_FALSE(q.Tick(t + 10s).card);
    q.Push("Plugin", "short", NoticeKind::Plugin, 100);
    EXPECT_TRUE(q.Tick(t + 11s).card);
    for (int i = 0; i < 20; ++i)
        q.Push("Queued", std::to_string(i));
    EXPECT_TRUE(q.Full());
    EXPECT_EQ(q.Tick(t + 11050ms).card->body, "short");
    EXPECT_EQ(q.Tick(t + 11100ms).card->body, "13");
    q.ResetServer();
    EXPECT_FALSE(q.Tick(t + 12s).card);
}

TEST(Notification, ScopesChooseTheScreen) {
    using namespace std::chrono_literals;
    using namespace perlin::ui;
    Notifications q;
    const Notifications::Clock::time_point t{};

    const NoticeScope title{perlin::screen::Id::Title};
    const NoticeScope servers{perlin::screen::Id::Title, 1};
    const NoticeScope inventory{perlin::screen::Id::Inventory, 0, 0, true};
    q.Push("First", "Dismiss me", NoticeKind::Social);
    q.Push("Second", "Keep me", NoticeKind::Plugin);
    auto serial = q.Tick(t, title).card->serial;
    q.dismiss = {serial, 15, 20, 150, 16};
    EXPECT_FALSE(q.DismissAt(14, 20));
    EXPECT_FALSE(q.DismissAt(165, 21));
    EXPECT_FALSE(q.DismissAt(20, 36));
    EXPECT_TRUE(q.DismissAt(15, 20));
    EXPECT_FALSE(q.DismissAt(15, 20));
    auto second = q.Tick(t + 1s, title);
    EXPECT_EQ(second.card->title, "Second");
    EXPECT_EQ(second.remaining, 1);
    q.dismiss = {serial, 15, 20, 150, 16};
    EXPECT_FALSE(q.DismissAt(16, 21));

    q.Push("HUD", "server warning", NoticeKind::Warning);
    EXPECT_FALSE(q.Tick(t + 2s, servers).card);
    EXPECT_EQ(q.Tick(t + 3s).card->title, "HUD");
    q.dismiss = {q.Tick(t + 3s).card->serial, 0, 0, 100, 20};
    EXPECT_FALSE(q.DismissAt(5, 5));
    q.Push("Inventory", "inventory only", NoticeKind::Plugin);
    EXPECT_EQ(q.Tick(t + 4s, inventory).card->title, "Inventory");
    EXPECT_FALSE(q.Tick(t + 5s, servers).card);
    EXPECT_EQ(q.Tick(t + 20s).remaining, .8f);
    EXPECT_FALSE(q.Tick(t + 21s, {}, false).card);
    EXPECT_EQ(q.Tick(t + 50s).remaining, .6f);
    EXPECT_EQ(q.Tick(t + 51s, inventory).remaining, .8f);
    q.ResetServer();
    EXPECT_FALSE(q.Tick(t + 52s, inventory).card);
    EXPECT_FALSE(q.Tick(t + 53s).card);
    EXPECT_EQ(q.Tick(t + 54s, title).remaining, .8f);
}

TEST(Notification, QueueIsLimited) {
    using namespace std::chrono_literals;
    using namespace perlin::ui;
    const Notifications::Clock::time_point t{};

    const NoticeScope title{perlin::screen::Id::Title};

    Notifications overflow;
    for (int i = 0; i < 8; ++i) {
        overflow.Push("Pending", std::to_string(i), NoticeKind::Plugin);
    }
    EXPECT_FALSE(overflow.Full());
    EXPECT_EQ(overflow.Tick(t).card->body, "0");
    EXPECT_TRUE(overflow.Full());
    overflow.Push("Menu", "active", NoticeKind::Social);
    EXPECT_EQ(overflow.Tick(t + 1s, title).card->body, "active");
    overflow.Push("HUD", "new");
    EXPECT_EQ(overflow.Tick(t + 2s, title).remaining, .8f);
    overflow.ResetServer();
    EXPECT_FALSE(overflow.Full());
    EXPECT_EQ(overflow.Tick(t + 3s, title).remaining, .6f);
    for (int i = 0; i < 40; ++i) {
        overflow.Push("Menu", std::to_string(i), NoticeKind::Plugin);
    }
    EXPECT_EQ(overflow.Tick(t + 4s, title).card->body, "active");
    EXPECT_EQ(overflow.Tick(t + 6s, title).card->body, "9");
}
