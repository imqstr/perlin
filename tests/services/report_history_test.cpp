#include "client/systems/diagnostics/report/History.hpp"

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <string>
#include <vector>

namespace {
    using namespace perlin::report;
    using testing::ElementsAre;

    constexpr Setup kOldBuild{.build = 100, .updates = true}, kNewBuild{.build = 101, .updates = true};
    const Answer kFixed{Progress::Fixed, 101, "It floats now."};

    History Sent() {
        History history;
        history.Add({"AAAAAAAA", Failure::None, "keyA"}, {Kind::Bug, "Boat sinks", "On ice", {}}, 1000);
        history.Add({"BBBBBBBB"}, {Kind::Idea, "Longer nights", "Please", {}}, 2000);
        return history;
    }

    std::vector<std::string> NewsOf(const History& history, const Setup& setup) {
        std::vector<std::string> ids;
        for (const Past& past : history.News(setup))
            ids.push_back(past.id);
        return ids;
    }

    TEST(ReportHistory, RemembersReportsAcrossStarts) {
        History history = Sent();
        EXPECT_EQ(history.Reports().front().id, "BBBBBBBB") << "the newest comes first";
        EXPECT_TRUE(history.Take({{"AAAAAAAA", kFixed}}));
        const History read = History::FromJson(history.ToJson());
        EXPECT_EQ(read.Reports(), history.Reports());
        EXPECT_EQ(read.Reports()[1].answer, kFixed);
        EXPECT_FALSE(read.Reports()[1].read);
        EXPECT_EQ(read.Reports()[1].sentAt, 1000);
    }

    TEST(ReportHistory, AFixIsNewsWhenThePlayerHasIt) {
        History history = Sent();
        history.Take({{"AAAAAAAA", kFixed}});
        EXPECT_TRUE(NewsOf(history, kOldBuild).empty()) << "the update comes by itself";
        EXPECT_THAT(NewsOf(history, {.build = 100}), ElementsAre("AAAAAAAA")) << "the player has to update";
        EXPECT_THAT(NewsOf(history, kNewBuild), ElementsAre("AAAAAAAA"));
        EXPECT_FALSE(HasFix(history.Reports()[1], kOldBuild));
        EXPECT_TRUE(HasFix(history.Reports()[1], kNewBuild));
        EXPECT_TRUE(HasFix(history.Reports()[1], {})) << "an own build has no number";
    }

    TEST(ReportHistory, NewsIsToldOnce) {
        History history = Sent();
        history.Take({{"AAAAAAAA", kFixed}});
        EXPECT_FALSE(history.MarkRead(kOldBuild)) << "nothing was told yet";
        EXPECT_TRUE(history.MarkRead(kNewBuild));
        EXPECT_TRUE(NewsOf(history, kNewBuild).empty());
        EXPECT_FALSE(history.Take({{"AAAAAAAA", kFixed}})) << "the same answer again";
        EXPECT_TRUE(NewsOf(history, kNewBuild).empty());
        EXPECT_TRUE(history.Take({{"AAAAAAAA", {Progress::NeedsInfo, 0, "Which boat?"}}}));
        EXPECT_THAT(NewsOf(history, kNewBuild), ElementsAre("AAAAAAAA")) << "another answer is news again";
    }

    TEST(ReportHistory, OnlySomeAnswersAreNews) {
        History history = Sent();
        history.Take({{"AAAAAAAA", {Progress::Working}}});
        EXPECT_TRUE(NewsOf(history, kNewBuild).empty());
        history.Take({{"AAAAAAAA", {Progress::NotABug}}, {"BBBBBBBB", {Progress::NeedsInfo}}});
        EXPECT_THAT(NewsOf(history, kNewBuild), ElementsAre("BBBBBBBB", "AAAAAAAA"));
        history.Take({});
        EXPECT_TRUE(NewsOf(history, kNewBuild).empty()) << "the developers took the answers back";
    }

    TEST(ReportHistory, KeepsTheNewest) {
        History history;
        for (int i = 0; i < 60; ++i)
            history.Add({std::to_string(i)}, {Kind::Bug, "Title", "Text", {}}, i);
        EXPECT_EQ(history.Reports().size(), 50u);
        EXPECT_EQ(history.Reports().front().id, "59");
    }

    TEST(ReportHistory, ReadsTheFileWithTheAnswers) {
        const auto answers = ReadAnswers(200, R"({
 "7K3QF2": {"state": "needs_info", "at": "2026-12-25"},
 "AAAAAAAA": {"state": "fixed", "build": 101, "note": "It floats now.", "at": "2026-12-25"}
})");
        ASSERT_TRUE(answers);
        EXPECT_EQ(*answers, (Answers{{"7K3QF2", {Progress::NeedsInfo}}, {"AAAAAAAA", kFixed}}));
        EXPECT_EQ(ReadAnswers(200, "{}"), Answers{});
    }

    TEST(ReportHistory, StrangeAnswersDoNoHarm) {
        for (const char* file : {"", "[]", "{", "null", "404: Not Found"})
            EXPECT_FALSE(ReadAnswers(200, file)) << file;
        EXPECT_FALSE(ReadAnswers(404, "{}"));
        const std::string longNote(5000, 'x');
        const auto answers =
            ReadAnswers(200, R"({"AAAAAAAA":{"state":"exploded","build":-5,"note":")" + longNote +
                                 R"("},"BBBBBBBB":{"state":7,"build":1e300,"note":[]},"CCCCCCCC":5})");
        ASSERT_TRUE(answers);
        EXPECT_EQ(answers->at("AAAAAAAA").progress, Progress::Sent);
        EXPECT_EQ(answers->at("AAAAAAAA").build, 0);
        EXPECT_LE(Length(answers->at("AAAAAAAA").note), 200u);
        EXPECT_GE(answers->at("BBBBBBBB").build, 0);
        EXPECT_EQ(answers->at("CCCCCCCC"), Answer{});

        History history = Sent();
        EXPECT_FALSE(history.Take({{"CCCCCCCC", kFixed}})) << "a report of somebody else";
        for (const char* file : {"", "{}", "[5,null,{}]", R"([{"id":5}])"})
            EXPECT_TRUE(History::FromJson(file).Reports().empty()) << file;
    }

    TEST(ReportHistory, ADeletedReportWaitsForTheServer) {
        History history = Sent();
        EXPECT_EQ(history.ToDelete(), nullptr);
        history.Delete("BBBBBBBB");
        EXPECT_EQ(history.ToDelete(), nullptr) << "without its key the server would refuse";
        history.Take({{"AAAAAAAA", kFixed}});
        history.Delete("AAAAAAAA");
        EXPECT_TRUE(history.News(kNewBuild).empty());

        history = History::FromJson(history.ToJson());
        ASSERT_NE(history.ToDelete(), nullptr);
        EXPECT_EQ(history.ToDelete()->id, "AAAAAAAA");
        EXPECT_EQ(history.ToDelete()->key, "keyA");
        history.Remove("AAAAAAAA");
        EXPECT_EQ(history.ToDelete(), nullptr);
        EXPECT_EQ(history.Reports().size(), 1u);
    }

    TEST(ReportHistory, AFollowUpNamesTheReport) {
        const Past past{.id = "AAAAAAAA", .title = std::string(100, 'x'), .answer = kFixed};
        const Draft draft = FollowUp(past);
        EXPECT_TRUE(draft.title.starts_with("Still broken: x"));
        EXPECT_LE(Length(draft.title), kTitleLimit);
        EXPECT_TRUE(draft.description.contains("AAAAAAAA"));
        EXPECT_EQ(FollowUp({.id = "A", .title = "Nights", .kind = Kind::Idea}).title, "More about: Nights");
    }
}
