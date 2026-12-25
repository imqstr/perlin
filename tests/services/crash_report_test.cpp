#include "client/systems/diagnostics/report/CrashReport.hpp"
#include "../support/SavedEnvironment.hpp"
#include "../support/TempDirectory.hpp"
#include "client/services/reports/Reports.hpp"
#include "client/systems/config/Options.hpp"
#include "util/FileIo.hpp"
#include "util/JsonValue.hpp"

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <string>
#include <vector>

namespace {
    using namespace perlin;
    using namespace perlin::crash;
    using testing::HasSubstr;
    using testing::Not;
    using testing::SizeIs;
    using testing::StartsWith;

    constexpr int64_t kNow = 1'800'000'000;
    constexpr int64_t kHour = 60 * 60;

    // Where the modules of one run lie in memory.
    struct CrashedRun {
        std::string id = "0123456789abcdef";
        std::string reason = "SIGSEGV";
        std::string version = "1.2.3", commit = "abc123";
        std::vector<uint64_t> offsets{0x1000, 0x2000, 0x3000};
        std::vector<std::string> names{"", "_ZN6perlin4Game6UpdateEf", "main"};

        std::vector<Frame> Frames() const {
            std::vector<Frame> frames;
            for (const uint64_t offset : offsets) {
                Frame& frame = frames.emplace_back();
                frame.SetModule("/Applications/Perlin.app/Contents/MacOS/Perlin");
                frame.offset = offset;
            }
            return frames;
        }

        std::string MarkerText() const {
            static FixedText text;
            text.Clear();
            PutMarker(text, id, reason, Frames());
            return std::string(text.View());
        }

        std::string TraceText() const {
            static FixedText text;
            text.Clear();
            PutTrace(text, id, reason, " (code 1, address 0x0)", Frames());
            for (size_t i = 0; i < names.size(); ++i)
                if (!names[i].empty())
                    PutName(text, i, names[i], 0x12);
            return std::string(text.View());
        }

        std::string LogText(bool trace = true) const {
            report::System system{.version = version, .commit = commit, .os = "Linux", .place = "server"};
            return LogOpening(id) + "[report] " + report::SystemLine(system) + "\n[net] joined\n" +
                   (trace ? TraceText() : "") + "[net] a line of another thread\n";
        }
    };

    Decision DecideOn(const CrashedRun& run, const std::string& history = {}, int64_t now = kNow) {
        return Decide({.marker = run.MarkerText(), .history = history, .previousLog = run.LogText()}, true,
                      now);
    }

    TEST(CrashMarker, SaysWhatTheHandlerSaw) {
        const CrashedRun run;
        EXPECT_EQ(ReadMarker(run.MarkerText()),
                  (Marker{run.id, "SIGSEGV", {"Perlin+0x1000", "Perlin+0x2000", "Perlin+0x3000"}}));
    }

    TEST(CrashMarker, IsNothingWhenAnythingIsMissing) {
        const std::string whole = CrashedRun{}.MarkerText();
        for (size_t length = 0; length < whole.size(); ++length)
            EXPECT_FALSE(ReadMarker(whole.substr(0, length))) << length;
        EXPECT_FALSE(ReadMarker(whole + "more"));
        EXPECT_FALSE(ReadMarker("something else\n" + whole));
        CrashedRun nothing;
        nothing.offsets.clear();
        EXPECT_FALSE(ReadMarker(nothing.MarkerText()));
    }

    TEST(CrashMarker, KeepsTheTopOfADeepStack) {
        CrashedRun deep;
        deep.offsets.assign(64, 0x10);
        EXPECT_THAT(ReadMarker(deep.MarkerText())->frames, SizeIs(kMarkerFrames));
    }

    TEST(CrashDecision, AMarkerWithItsLogIsACrash) {
        const CrashedRun run;
        const auto crash = FindCrash(run.MarkerText(), run.LogText());
        ASSERT_TRUE(crash);
        EXPECT_EQ(crash->system.version, "1.2.3");
        EXPECT_EQ(Title(*crash), "SIGSEGV in perlin::Game::Update");
        EXPECT_THAT(Description(*crash), StartsWith("SIGSEGV in run 0123456789abcdef (code 1, address 0x0)\n"
                                                    "#0 Perlin+0x1000\n"
                                                    "#1 perlin::Game::Update(float)+0x12 [Perlin+0x2000]\n"));
    }

    TEST(CrashDecision, WithoutAMarkerNothingWasACrash) {
        const CrashedRun run;
        EXPECT_FALSE(FindCrash("", run.LogText()));
        EXPECT_FALSE(FindCrash("", run.LogText(false)));
    }

    TEST(CrashDecision, TheMarkerOfAnotherRunDoesNotCount) {
        const CrashedRun run;
        CrashedRun other;
        other.id = "fedcba9876543210";
        EXPECT_FALSE(FindCrash(other.MarkerText(), run.LogText()));
        // Two games at once: the log of one, with the trace of the other in it.
        EXPECT_FALSE(FindCrash(other.MarkerText(), run.LogText(false) + other.TraceText()));
    }

    TEST(CrashDecision, TheLogHasToHoldTheTraceOfTheMarker) {
        const CrashedRun run;
        EXPECT_FALSE(FindCrash(run.MarkerText(), run.LogText(false)));
        const std::string log = run.LogText();
        EXPECT_FALSE(FindCrash(run.MarkerText(), log.substr(0, log.find("[crash] #2"))));
        CrashedRun elsewhere = run;
        elsewhere.offsets = {0x9000};
        EXPECT_FALSE(FindCrash(run.MarkerText(), elsewhere.LogText()));
        CrashedRun unknownVersion = run;
        unknownVersion.version.clear();
        EXPECT_FALSE(FindCrash(run.MarkerText(), unknownVersion.LogText()));
    }

    TEST(CrashDecision, TheReportHoldsTheLastLogAndTheSystemOfThatRun) {
        const CrashedRun run;
        const Decision decision = DecideOn(run);
        ASSERT_THAT(decision.outgoing, SizeIs(1));
        const report::Report& sent = decision.outgoing[0].report;
        EXPECT_TRUE(decision.crashed);
        EXPECT_EQ(sent.text.kind, report::Kind::Crash);
        EXPECT_EQ(sent.previousLog, run.LogText());
        EXPECT_EQ(sent.log, "");
        EXPECT_EQ(sent.text.contact, "");
        EXPECT_EQ(sent.system.place, "server");
        EXPECT_EQ(sent.system.commit, "abc123");
    }

    TEST(CrashDecision, NothingIsSentWithTheSwitchOff) {
        const CrashedRun run;
        const Decision decision =
            Decide({.marker = run.MarkerText(), .previousLog = run.LogText()}, false, kNow);
        EXPECT_TRUE(decision.crashed);
        EXPECT_THAT(decision.outgoing, SizeIs(0));
        EXPECT_EQ(decision.history, "");
    }

    TEST(CrashDecision, TheSameCrashIsSentOncePerVersion) {
        CrashedRun run;
        const Decision first = DecideOn(run);
        ASSERT_THAT(first.outgoing, SizeIs(1));
        run.id = "1111111111111111";
        EXPECT_THAT(DecideOn(run, first.history, kNow + 1000 * kHour).outgoing, SizeIs(0));
        CrashedRun update = run;
        update.version = "1.2.4";
        EXPECT_THAT(DecideOn(update, first.history, kNow + 1000 * kHour).outgoing, SizeIs(1));
        CrashedRun nightly = run;
        nightly.commit = "def456";
        EXPECT_THAT(DecideOn(nightly, first.history, kNow + 1000 * kHour).outgoing, SizeIs(1));
    }

    TEST(CrashDecision, AtMostThreeReportsLeaveInADay) {
        std::string history;
        for (uint64_t i = 1; i <= 5; ++i) {
            CrashedRun run;
            run.offsets = {i};
            const Decision decision = DecideOn(run, history, kNow + static_cast<int64_t>(i));
            EXPECT_THAT(decision.outgoing, SizeIs(i <= 3 ? 1 : 0)) << i;
            history = decision.history;
        }
        CrashedRun later;
        later.offsets = {6};
        EXPECT_THAT(DecideOn(later, history, kNow + 25 * kHour).outgoing, SizeIs(1));
        // Turning the clock back opens nothing.
        EXPECT_THAT(DecideOn(later, history, kNow - kHour).outgoing, SizeIs(0));
    }

    TEST(CrashDecision, ABrokenHistoryIsAnEmptyOne) {
        EXPECT_THAT(DecideOn(CrashedRun{}, "not json").outgoing, SizeIs(1));
    }

    TEST(CrashSwitch, IsOffUntilThePlayerTurnsItOnAndIsSaved) {
        const test::TempDirectory data;
        const test::SavedEnvironment environment{"PERLIN_DATA_DIR"};
        env::Set("PERLIN_DATA_DIR", data.Path().string());
        Options options = Options::Load();
        EXPECT_FALSE(options.sendCrashReports);
        options.sendCrashReports = true;
        options.Save();
        EXPECT_TRUE(Options::Load().sendCrashReports);
    }

    TEST(CrashTitle, NamesTheBestFrame) {
        const auto title = [](std::vector<std::string> names) {
            CrashedRun run;
            run.names = std::move(names);
            return Title(*FindCrash(run.MarkerText(), run.LogText()));
        };
        EXPECT_EQ(title({"pthread_kill", "abort", "_ZN6perlin3RunEv"}), "SIGSEGV in perlin::Run");
        EXPECT_EQ(title({"_platform_memmove", "draw", "_ZN6perlin3RunEv"}), "SIGSEGV in perlin::Run");
        EXPECT_EQ(title({"_platform_memmove", "draw", "main"}), "SIGSEGV in _platform_memmove");
        EXPECT_EQ(title({"", "", ""}), "SIGSEGV in Perlin+0x1000");
        EXPECT_EQ(title({"perlin::Hud::Draw (C:\\perlin\\Hud.cpp:12)", "", ""}),
                  "SIGSEGV in perlin::Hud::Draw");
    }

    TEST(CrashTitle, FitsTheServer) {
        CrashedRun run;
        run.offsets.assign(64, 0x123456789);
        run.names.assign(64, "_ZN6perlin" + std::string("400") + std::string(400, 'x') + "Ev");
        const auto crash = FindCrash(run.MarkerText(), run.LogText());
        // The buffer of the handler ends before all names fit.
        ASSERT_TRUE(crash);
        EXPECT_LE(report::Length(Title(*crash)), report::kTitleLimit);
        EXPECT_LE(report::Length(Description(*crash)), report::kDescriptionLimit);
    }

    struct CrashFiles : testing::Test {
        test::TempDirectory data;
        std::vector<report::Report> sent;
        report::Outcome answer{"7K3QF2"};

        void Leave(const CrashedRun& run) const {
            ASSERT_TRUE(file::Write(data.Path() / kMarkerFile, run.MarkerText()));
            ASSERT_TRUE(file::Write(data.Path() / "perlin.prev.log", run.LogText()));
        }

        // A start of the game: whether the last run crashed.
        bool Start(bool allowed = true, int64_t now = kNow) {
            const Decision decision = services::PickUpCrash(data.Path(), allowed, now);
            EXPECT_FALSE(std::filesystem::exists(data.Path() / kMarkerFile));
            const auto arrived =
                services::SendCrashes(decision.outgoing, data.Path(), [this](const report::Report& report) {
                    sent.push_back(report);
                    return answer;
                });
            const bool accepted = answer.failure == report::Failure::None;
            EXPECT_THAT(arrived, SizeIs(accepted ? decision.outgoing.size() : 0));
            return decision.crashed;
        }
    };

    TEST_F(CrashFiles, AStartUsesTheMarkerUpBeforeItSends) {
        Leave(CrashedRun{});
        const Decision decision = services::PickUpCrash(data.Path(), true, kNow);
        EXPECT_THAT(decision.outgoing, SizeIs(1));
        EXPECT_FALSE(std::filesystem::exists(data.Path() / kMarkerFile));
        // The game crashed again before anything left.
        EXPECT_FALSE(Start());
        EXPECT_THAT(sent, SizeIs(0));
    }

    TEST_F(CrashFiles, ACrashAtEveryStartIsSentOnce) {
        for (int i = 0; i < 5; ++i) {
            CrashedRun run;
            run.id[0] = static_cast<char>('a' + i);
            Leave(run);
            EXPECT_TRUE(Start());
        }
        EXPECT_THAT(sent, SizeIs(1));
    }

    TEST_F(CrashFiles, TheSwitchOffDropsTheMarkerAndWhatWaits) {
        Leave(CrashedRun{});
        EXPECT_TRUE(Start(false));
        EXPECT_FALSE(Start(true));
        EXPECT_THAT(sent, SizeIs(0));

        Leave(CrashedRun{});
        answer = {{}, report::Failure::Offline};
        Start();
        EXPECT_THAT(sent, SizeIs(1));
        Start(false);
        Start(true);
        EXPECT_THAT(sent, SizeIs(1));
    }

    TEST_F(CrashFiles, WithoutANetworkItWaitsForOneLaterStart) {
        Leave(CrashedRun{});
        answer = {{}, report::Failure::Offline};
        Start();
        EXPECT_THAT(sent, SizeIs(1));
        Start(true, kNow + 48 * kHour);
        ASSERT_THAT(sent, SizeIs(2));
        EXPECT_EQ(sent[1], sent[0]);
        Start(true, kNow + 96 * kHour);
        EXPECT_THAT(sent, SizeIs(2));
    }

    TEST_F(CrashFiles, ARefusedReportIsNotTriedAgain) {
        Leave(CrashedRun{});
        answer = {{}, report::Failure::TooMany};
        Start();
        Start();
        EXPECT_THAT(sent, SizeIs(1));
    }

    TEST_F(CrashFiles, NothingToDoWithoutACrash) {
        ASSERT_TRUE(file::Write(data.Path() / "perlin.prev.log", CrashedRun{}.LogText(false)));
        EXPECT_FALSE(Start());
        EXPECT_FALSE(std::filesystem::exists(data.Path() / "crash-reports.json"));
    }

    TEST_F(CrashFiles, TokensInTheLastLogAreMasked) {
        CrashedRun run;
        ASSERT_TRUE(file::Write(data.Path() / kMarkerFile, run.MarkerText()));
        ASSERT_TRUE(file::Write(data.Path() / "perlin.prev.log",
                                run.LogText() + "access_token=0123456789abcdef0123\n"));
        EXPECT_TRUE(Start());
        ASSERT_THAT(sent, SizeIs(1));
        EXPECT_THAT(sent[0].previousLog, HasSubstr("access_token=[masked]"));
        EXPECT_THAT(sent[0].previousLog, Not(HasSubstr("0123456789abcdef0123")));
    }
}
