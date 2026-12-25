#include "client/systems/diagnostics/report/Sender.hpp"

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <functional>
#include <set>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace {
    using namespace perlin::report;

    // A background that runs when the test says so, and a server that answers what the test says.
    struct SenderTest : testing::Test {
        std::vector<std::function<void()>> background;
        std::vector<Draft> delivered;
        int status = 201;
        std::string body = "{\"id\":\"7K3QF2\"}";
        bool open = true;

        Sender sender{[this](const Draft& draft) -> Sender::Job {
                          return [this, draft] {
                              delivered.push_back(draft);
                              return ReadAnswer(status, body);
                          };
                      },
                      [this](std::function<void()> job) {
                          if (open)
                              background.push_back(std::move(job));
                          return open;
                      }};
        const Draft draft{Kind::Bug, "Title", "Text", "steve"};

        void RunBackground() {
            for (auto& job : std::exchange(background, {}))
                job();
        }
    };

    TEST_F(SenderTest, GoesFromWritingOverSendingToSent) {
        EXPECT_EQ(sender.Update().state, State::Writing);
        EXPECT_TRUE(sender.Send(draft));
        EXPECT_EQ(sender.Update().state, State::Sending);
        EXPECT_TRUE(delivered.empty());
        RunBackground();
        EXPECT_EQ(sender.Update(), (Status{State::Sent, "7K3QF2"}));
        EXPECT_THAT(delivered, testing::ElementsAre(draft));
        sender.Write();
        EXPECT_EQ(sender.Update(), Status{});
    }

    TEST(Sender, TellsOnceWhichReportArrived) {
        std::vector<std::pair<Draft, Outcome>> arrived;
        int status = 500;
        Sender sender{[&](const Draft&) -> Sender::Job {
                          return [&] {
                              return ReadAnswer(status, R"({"id":"7K3QF2AB","key":"secret"})");
                          };
                      },
                      [](std::function<void()> job) {
                          job();
                          return true;
                      },
                      [&](const Draft& draft, const Outcome& outcome) {
                          arrived.emplace_back(draft, outcome);
                      }};
        const Draft draft{Kind::Bug, "Title", "Text", {}};
        EXPECT_TRUE(sender.Send(draft));
        sender.Update();
        EXPECT_TRUE(arrived.empty());
        status = 201;
        EXPECT_TRUE(sender.Send(draft));
        sender.Update();
        sender.Update();
        EXPECT_THAT(arrived,
                    testing::ElementsAre(std::pair(draft, Outcome{"7K3QF2AB", Failure::None, "secret"})));
    }

    TEST_F(SenderTest, TwoQuickPressesSendOneReport) {
        EXPECT_TRUE(sender.Send(draft));
        EXPECT_FALSE(sender.Send(draft));
        RunBackground();
        // The answer is there, but the form has not seen it yet.
        EXPECT_FALSE(sender.Send(draft));
        EXPECT_EQ(delivered.size(), 1u);
        EXPECT_EQ(sender.Update().state, State::Sent);
    }

    TEST_F(SenderTest, AFailedReportCanBeSentAgain) {
        status = 0;
        body.clear();
        EXPECT_TRUE(sender.Send(draft));
        RunBackground();
        EXPECT_EQ(sender.Update(), (Status{State::Failed, "", Failure::Offline}));
        status = 201;
        body = "{\"id\":\"AAAAAA\"}";
        EXPECT_TRUE(sender.Send(draft));
        EXPECT_EQ(sender.Update().state, State::Sending);
        RunBackground();
        EXPECT_EQ(sender.Update().id, "AAAAAA");
        EXPECT_EQ(delivered.size(), 2u);
    }

    TEST_F(SenderTest, WritingOnDoesNotForgetAReportOnItsWay) {
        EXPECT_TRUE(sender.Send(draft));
        sender.Write();
        EXPECT_EQ(sender.Update().state, State::Sending);
    }

    TEST_F(SenderTest, AnIncompleteReportStaysHere) {
        EXPECT_FALSE(sender.Send({Kind::Bug, "Title", " ", {}}));
        EXPECT_EQ(sender.Update().state, State::Writing);
        EXPECT_TRUE(background.empty());
    }

    TEST_F(SenderTest, FailsWhenTheGameIsClosing) {
        open = false;
        EXPECT_FALSE(sender.Send(draft));
        EXPECT_EQ(sender.Update().state, State::Failed);
    }

    TEST_F(SenderTest, AJobThatThrowsIsAFailure) {
        Sender broken{[](const Draft&) -> Sender::Job {
                          return []() -> Outcome {
                              throw std::runtime_error("no memory");
                          };
                      },
                      [](std::function<void()> job) {
                          job();
                          return true;
                      }};
        EXPECT_TRUE(broken.Send(draft));
        EXPECT_EQ(broken.Update().state, State::Failed);
    }

    TEST(ReportAnswer, EveryErrorOfTheServerHasItsText) {
        const std::vector<std::pair<std::pair<int, std::string>, Failure>> answers{
            {{404, "not_found"}, Failure::Gone},
            {{405, "post_only"}, Failure::Gone},
            {{411, "length_required"}, Failure::Refused},
            {{413, "too_large"}, Failure::TooLarge},
            {{413, "log_too_large"}, Failure::TooLarge},
            {{400, "no_address"}, Failure::Refused},
            {{400, "invalid_report"}, Failure::Refused},
            {{400, "unknown_field"}, Failure::Refused},
            {{400, "invalid_kind"}, Failure::Refused},
            {{400, "missing_title"}, Failure::Incomplete},
            {{400, "missing_description"}, Failure::Incomplete},
            {{400, "too_long_description"}, Failure::TooLong},
            {{409, "duplicate"}, Failure::Duplicate},
            {{429, "too_many"}, Failure::TooMany},
            {{429, "busy"}, Failure::Busy},
            {{502, "not_delivered"}, Failure::Trouble},
            {{500, "failed"}, Failure::Trouble},
        };
        for (const auto& [answer, failure] : answers) {
            const Outcome outcome = ReadAnswer(answer.first, "{\"error\":\"" + answer.second + "\"}");
            EXPECT_EQ(outcome, (Outcome{"", failure})) << answer.second;
        }
        EXPECT_EQ(ReadAnswer(0, "").failure, Failure::Offline);
        EXPECT_EQ(ReadAnswer(503, "<html>").failure, Failure::Trouble);
        EXPECT_EQ(ReadAnswer(200, "<html>").failure, Failure::Trouble);
        EXPECT_EQ(ReadAnswer(201, "{\"id\":\"7K3QF2\"}"), (Outcome{"7K3QF2"}));

        std::set<std::string> texts;
        for (int i = 1; i <= static_cast<int>(Failure::Gone); ++i)
            texts.insert(TextOf(static_cast<Failure>(i)).english);
        EXPECT_EQ(texts.size(), static_cast<size_t>(Failure::Gone));
        EXPECT_FALSE(texts.contains(""));
    }
}
