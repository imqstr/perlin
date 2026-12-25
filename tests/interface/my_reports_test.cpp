#include "client/screen/screens/pause/MyReports.hpp"

#include <gtest/gtest.h>

#include <string>
#include <vector>

namespace {
    using namespace perlin;
    using namespace perlin::screen::my_reports;
    using report::Kind;
    using report::Past;
    using report::Progress;

    constexpr report::Setup kSetup{.build = 101, .updates = true};

    Past Report(const std::string& title, report::Answer answer = {}, Kind kind = Kind::Bug) {
        return {.id = "7K3QF2AB",
                .title = title,
                .kind = kind,
                .sentAt = 1798070400,
                .answer = std::move(answer)};
    }

    std::string Shown(const std::vector<Past>& reports, bool news) {
        const Layout layout = Arrange(427, 240, reports, kSetup, 0);
        return ui::DumpScene(Draw(layout, reports, kSetup, news, 427, 240, false));
    }

    TEST(MyReports, TellWhatWasFixed) {
        const Past fixed = Report("Boat sinks", {Progress::Fixed, 101, "It floats now."});
        const std::string one = Shown({fixed}, true);
        for (const char* text : {"Your issue has been fixed!", "Boat sinks", "It floats now.", "Still Broken",
                                 "2026-12-24", "7K3QF2AB", "All Reports"})
            EXPECT_TRUE(one.contains(text)) << text;
        EXPECT_TRUE(Shown({fixed, fixed}, true).contains("Your issues have been fixed!"));
        EXPECT_TRUE(Shown({fixed, Report("Doors", {Progress::NeedsInfo})}, true).contains("News About"));
        EXPECT_TRUE(Shown({Report("Nights", {Progress::Fixed}, Kind::Idea)}, true).contains("Added"));
    }

    TEST(MyReports, OnlyAFixThePlayerHasCanStillBeBroken) {
        const std::string later = Shown({Report("Boat sinks", {Progress::Fixed, 102})}, false);
        EXPECT_TRUE(later.contains("update Perlin"));
        EXPECT_FALSE(later.contains("Still Broken"));
        EXPECT_TRUE(Shown({Report("Boat sinks", {Progress::NeedsInfo})}, false).contains("Answer"));
        EXPECT_FALSE(Shown({Report("Boat sinks")}, false).contains("Answer"));
        EXPECT_TRUE(Shown({}, false).contains("You have not reported anything yet."));
    }

    TEST(MyReports, AskBeforeTheyDelete) {
        Past mine = Report("Boat sinks", {Progress::Fixed, 101});
        EXPECT_FALSE(Arrange(427, 240, {mine}, kSetup, 0).rows[0].canRemove) << "no key, no button";
        mine.key = "secret";
        const auto press = [&](std::string_view asked, auto box) {
            const Layout l = Arrange(427, 240, {mine}, kSetup, 0, asked);
            const Box& at = l.rows[0].*box;
            EXPECT_LE(l.rows[0].reply.x + l.rows[0].reply.w, l.rows[0].remove.x);
            return Find(l, at.x + 2, at.y + 2).target;
        };
        EXPECT_EQ(press("", &Row::remove), Target::Ask);
        EXPECT_EQ(press("", &Row::reply), Target::Reply);
        EXPECT_EQ(press("7K3QF2AB", &Row::reply), Target::Delete);
        EXPECT_EQ(press("7K3QF2AB", &Row::remove), Target::Ask);
        const std::vector<Past> list{mine};
        const std::string asked = ui::DumpScene(
            Draw(Arrange(427, 240, list, kSetup, 0, mine.id), list, kSetup, false, 427, 240, false));
        EXPECT_TRUE(asked.contains("Delete it for good?"));
        EXPECT_FALSE(asked.contains("Still Broken"));
        EXPECT_FALSE(asked.contains("secret"));

        mine.deleting = true;
        const Row row = Arrange(427, 240, {mine}, kSetup, 0, mine.id).rows[0];
        EXPECT_FALSE(row.canRemove || row.canReply);
        EXPECT_TRUE(Shown({mine}, false).contains("Being deleted"));
    }

    TEST(MyReports, AnswersArePlainText) {
        const std::string scene = Shown({Report("\xC2\xA7"
                                                "k<b>x</b>",
                                                {Progress::NotABug, 0,
                                                 "\xC2\xA7"
                                                 "4red"})},
                                        false);
        EXPECT_TRUE(scene.contains("\xC2\xA7"
                                   "k<b>x</b>"));
        EXPECT_TRUE(scene.contains("\xC2\xA7"
                                   "4red"));
    }

    TEST(MyReports, FitAndScrollOnEveryScreen) {
        const std::string note(200, 'w');
        std::vector<Past> reports(20, Report(std::string(100, 'W'), {Progress::Fixed, 1, note}));
        for (const auto [width, height] : {std::pair{320, 240}, {427, 240}, {960, 540}}) {
            const Layout top = Arrange(width, height, reports, kSetup, -50);
            EXPECT_EQ(top.scroll, 0);
            EXPECT_GE(top.frame.x, 0);
            EXPECT_GE(top.frame.y, 0);
            EXPECT_LE(top.frame.x + top.frame.w, static_cast<float>(width));
            EXPECT_LE(top.frame.y + top.frame.h, static_cast<float>(height));
            EXPECT_LE(top.list.y + top.list.h, top.close.y);
            const Box& reply = top.rows.front().reply;
            const Hit first = Find(top, reply.x + 2, reply.y + 2);
            EXPECT_EQ(first.target, Target::Reply);
            EXPECT_EQ(first.row, 0u);

            const Layout end = Arrange(width, height, reports, kSetup, 1e6f);
            EXPECT_EQ(end.scroll, end.lastScroll);
            const Box& last = end.rows.back().frame;
            EXPECT_FLOAT_EQ(last.y + last.h, end.list.y + end.list.h);
            for (const Row& row : end.rows)
                if (row.reply.y + row.reply.h <= end.list.y)
                    EXPECT_EQ(Find(end, row.reply.x + 2, row.reply.y + 2).target, Target::None)
                        << "a hidden button cannot be pressed";
            EXPECT_EQ(Find(end, end.close.x + 2, end.close.y + 2).target, Target::Close);
            EXPECT_EQ(Find(end, end.other.x + 2, end.other.y + 2).target, Target::Other);
        }
    }
}
