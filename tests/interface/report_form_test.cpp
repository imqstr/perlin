#include "client/screen/screens/pause/ReportForm.hpp"
#include "client/screen/screens/pause/PauseScreen.hpp"
#include "client/systems/bindings/Keys.hpp"

#include <gtest/gtest.h>

#include <string>

namespace {
    using namespace perlin;
    using namespace perlin::screen::report_form;
    using Typed = InputManager::Typed;

    constexpr int kWidth = 427, kHeight = 240;

    struct ReportFormTest : testing::Test {
        Form form;
        Layout layout = Arrange(kWidth, kHeight, {.hasLog = true}, false);
        const Layout sentLayout = Arrange(kWidth, kHeight, {.hasLog = true}, true);

        void Write(const std::string& text) {
            for (const char c : text)
                form.Type(c == '\n' ? Typed{.key = Key::Enter} : Typed{.character = true, .key = c});
        }

        Target Press(const Box& box) {
            return form.Point(layout, {.x = box.x + 5, .y = box.y + 5, .pressed = true});
        }

        std::string Shown(const report::Status& status) const {
            const bool sent = status.state == report::State::Sent;
            return ui::DumpScene(form.Draw(sent ? sentLayout : layout, status, kWidth, kHeight, false, true));
        }
    };

    TEST_F(ReportFormTest, IsFilledInWithTheKeyboard) {
        form.Type({.key = Key::Tab});
        Write("Doors\n");
        Write("They are\nupside down");
        form.Type({.key = Key::Tab});
        Write("steve");
        EXPECT_EQ(form.draft, (report::Draft{report::Kind::Bug, "Doors", "They are\nupside down", "steve"}));
        form.Type({.key = Key::Tab, .shift = true});
        EXPECT_EQ(form.Focused(), Field::Description);
        EXPECT_FALSE(form.TakeSubmit());
        form.Type({.key = Key::Enter, .ctrl = true});
        EXPECT_TRUE(form.TakeSubmit());
        EXPECT_FALSE(form.TakeSubmit());
        EXPECT_FALSE(form.Type({.key = Key::Escape}));
    }

    TEST_F(ReportFormTest, IsFilledInWithThePointer) {
        EXPECT_EQ(Press(layout.idea), Target::Idea);
        EXPECT_EQ(form.draft.kind, report::Kind::Idea);
        EXPECT_EQ(Press(layout.title), Target::Title);
        Write("Longer nights");
        EXPECT_EQ(Press(layout.description), Target::Description);
        Write("Please");
        EXPECT_EQ(form.draft.title, "Longer nights");
        EXPECT_EQ(form.draft.description, "Please");
        EXPECT_EQ(Press(layout.send), Target::Send);
        EXPECT_EQ(Press(layout.close), Target::Close);
    }

    TEST_F(ReportFormTest, TheArrowsMoveBetweenLines) {
        Press(layout.description);
        Write("one\ntwo");
        form.Type({.key = Key::Up});
        Write("!");
        EXPECT_EQ(form.draft.description, "one!\ntwo");
        form.Type({.key = Key::Down});
        Write("?");
        EXPECT_EQ(form.draft.description, "one!\ntwo?");
    }

    TEST_F(ReportFormTest, NoTextIsLongerThanTheServerTakes) {
        Press(layout.title);
        Write(std::string(200, 'x'));
        EXPECT_EQ(form.draft.title.size(), report::kTitleLimit);
        form.draft.title.clear();
        form.Focus(Field::Title);
        for (int i = 0; i < 100; ++i)
            form.Type({.character = true, .key = 0x1F600});
        EXPECT_LE(report::Length(form.draft.title), report::kTitleLimit);
    }

    TEST_F(ReportFormTest, KeepsTheTextWhenItFailsAndWhenThePageCloses) {
        form.draft = {report::Kind::Idea, "Title", "Text", "steve"};
        const report::Draft written = form.draft;
        form.Follow({.state = report::State::Failed, .failure = report::Failure::Offline});
        form.Focus(Field::None);
        EXPECT_EQ(form.draft, written);
        EXPECT_NE(Shown({.state = report::State::Failed, .failure = report::Failure::Offline})
                      .find("Could not reach"),
                  std::string::npos);
    }

    TEST_F(ReportFormTest, NothingChangesWhileItIsSent) {
        form.draft = {report::Kind::Bug, "Title", "Text", {}};
        form.Focus(Field::Title);
        form.Follow({.state = report::State::Sending});
        Write("more");
        EXPECT_EQ(Press(layout.idea), Target::None);
        EXPECT_EQ(form.draft, (report::Draft{report::Kind::Bug, "Title", "Text", {}}));
    }

    TEST_F(ReportFormTest, ShowsTheNumberOfASentReportAndStartsANewOne) {
        form.draft = {report::Kind::Idea, "Title", "Text", "steve"};
        const report::Status sent{report::State::Sent, "7K3QF2"};
        form.Follow(sent);
        EXPECT_EQ(form.draft, (report::Draft{report::Kind::Bug, {}, {}, "steve"}));
        EXPECT_NE(Shown(sent).find("7K3QF2"), std::string::npos);
    }

    TEST_F(ReportFormTest, SharingIsIndependentAndKeepsTheDraft) {
        form.draft.title = "My report";
        EXPECT_TRUE(Shown({}).contains("Data Sharing"));
        Press(layout.sharing);
        ASSERT_TRUE(form.SharingOpen());
        layout = Arrange(kWidth, kHeight, {.hasLog = true, .lastRunCrashed = true}, false, Field::None, true);
        report::Sharing saved;
        const std::string plain = ui::DumpScene(form.Draw(layout, {}, kWidth, kHeight, false, true, saved));
        EXPECT_TRUE(plain.contains("perlin.log"));
        EXPECT_TRUE(plain.contains("perlin.prev.log"));
        EXPECT_TRUE(plain.contains("Server addresses"));
        Press(layout.choices[3]);
        EXPECT_TRUE(form.ApplySharingChoice(saved, true));
        EXPECT_EQ(saved, (report::Sharing{.serverAddresses = false}));
        Press(layout.choices[1]);
        EXPECT_TRUE(form.ApplySharingChoice(saved, true));
        Press(layout.choices[3]);
        EXPECT_FALSE(form.ApplySharingChoice(saved, true));
        Press(layout.choices[1]);
        EXPECT_TRUE(form.ApplySharingChoice(saved, true));
        EXPECT_EQ(saved, (report::Sharing{.serverAddresses = false}));
        form.Type({.key = Key::Tab});
        form.Type({.key = Key::Space});
        EXPECT_TRUE(form.ApplySharingChoice(saved, true));
        EXPECT_EQ(saved, (report::Sharing{.systemInfo = false, .serverAddresses = false}));
        Press(layout.close);
        EXPECT_FALSE(form.SharingOpen());
        EXPECT_EQ(form.draft.title, "My report");
    }

    TEST_F(ReportFormTest, LeadsToTheOlderReportsWhenThereAreSome) {
        EXPECT_FALSE(Shown({}).contains("My Reports"));
        for (const bool sent : {false, true}) {
            layout = Arrange(320, kHeight, {.hasLog = true, .hasReports = true}, sent);
            EXPECT_EQ(Press(layout.mine), Target::Mine);
            EXPECT_LE(layout.mine.x + layout.mine.w, layout.frame.x + layout.frame.w);
            EXPECT_LE(layout.frame.y, layout.mine.y);
            EXPECT_EQ(Press(layout.privacy), Target::Privacy);
            EXPECT_GE(layout.privacy.x, layout.frame.x);
            EXPECT_EQ(layout.privacy.y, layout.mine.y);
            if (!sent)
                EXPECT_LE(layout.mine.y + layout.mine.h, layout.bug.y);
        }
    }

    TEST(ReportFormLayout, FitsOnEveryScreen) {
        for (const auto [width, height] : {std::pair{320, 240}, {427, 240}, {640, 360}, {960, 540}})
            for (const bool crashed : {false, true}) {
                const Layout l = Arrange(width, height, {.hasLog = true, .lastRunCrashed = crashed}, false);
                EXPECT_GE(l.frame.x, 0);
                EXPECT_GE(l.frame.y, 0);
                EXPECT_LE(l.frame.x + l.frame.w, static_cast<float>(width));
                EXPECT_LE(l.frame.y + l.frame.h, static_cast<float>(height));
                float bottom = l.headingTop;
                for (const Box& box : {l.bug, l.title, l.description, l.contact}) {
                    EXPECT_GE(box.y, bottom);
                    bottom = box.y + box.h;
                }
                EXPECT_GE(l.noticeTop, bottom);
                EXPECT_LE(l.noticeTop + 10 * static_cast<float>(l.notice.size()), l.send.y);
            }
    }

    TEST(ReportFormLayout, AScreenKeyboardLeavesTheFieldFree) {
        for (const Field field : {Field::Title, Field::Description, Field::Contact}) {
            const Layout l = Arrange(kWidth, kHeight, {.hasLog = true}, false, field);
            const Box& box = field == Field::Title         ? l.title
                             : field == Field::Description ? l.description
                                                           : l.contact;
            EXPECT_GE(box.y, 0);
            EXPECT_LE(box.y + box.h, kHeight / 2);
        }
    }

    TEST(ReportFormEntry, KeepsItsOwnButtonInTheJavaMenu) {
        ui::PauseScreenText text;
        EXPECT_TRUE(ui::SceneHasId(ui::BuildPauseScreen(text, kWidth, kHeight), ui::kPauseReportId));
        text.showJavaStats = true;
        EXPECT_TRUE(ui::SceneHasId(ui::BuildPauseScreen(text, kWidth, kHeight), ui::kPauseReportId));
    }
}
