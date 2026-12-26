#include "client/services/reports/Reports.hpp"
#include "client/systems/diagnostics/report/LogText.hpp"
#include "client/systems/diagnostics/report/Report.hpp"
#include "../support/TempDirectory.hpp"
#include "util/FileIo.hpp"
#include "util/JsonValue.hpp"
#include "util/Log.hpp"

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <fstream>
#include <set>
#include <sstream>
#include <string>

namespace {
    using namespace perlin;
    using namespace perlin::report;
    using testing::EndsWith;
    using testing::HasSubstr;
    using testing::Not;
    using testing::StartsWith;

    Report FullReport() {
        return {{Kind::Idea, "Longer nights", "Line one\nLine \"two\"", "steve"},
                {"1.2.3", "abc123", "macOS 26.6 arm64", "Apple M3", "Metal", "Java 1.20.1", "server"},
                "log text",
                {}};
    }

    std::set<std::string> FieldNames(const std::string& text) {
        json::Value root;
        std::string error;
        EXPECT_TRUE(json::Value::Parse(text, root, error)) << error;
        std::set<std::string> names;
        for (const auto& [name, value] : *root.GetIf<json::Value::Object>())
            names.insert(name);
        return names;
    }

    std::string Masked(const std::string& text) {
        return MaskPrivate(text);
    }

    TEST(ReportContent, HoldsWhatThePlayerWroteAndTheMachine) {
        const std::string json = ToJson(FullReport());
        EXPECT_EQ(FieldNames(json),
                  (std::set<std::string>{"kind", "title", "description", "contact", "version", "commit", "os",
                                         "gpu", "renderer", "game", "place"}));
        Report read = FromJson(json);
        read.log = "log text";
        EXPECT_EQ(read, FullReport());
    }

    TEST(ReportContent, LeavesOutWhatIsNotKnown) {
        const Report report{{Kind::Bug, "Title", "Text", "  "}, {.version = "dev"}};
        EXPECT_EQ(FieldNames(ToJson(report)),
                  (std::set<std::string>{"kind", "title", "description", "version"}));
    }

    TEST(ReportContent, KeepsTheLimitsOfTheServer) {
        std::string smiles;
        for (int i = 0; i < 80; ++i)
            smiles += "\U0001F600";
        EXPECT_EQ(Length(smiles), 160u);
        EXPECT_EQ(Length(Shorten(smiles, kTitleLimit)), kTitleLimit);
        EXPECT_EQ(Shorten("héllo", 2), "hé");

        Report report = FullReport();
        report.text.description.assign(5000, 'x');
        report.system.gpu.assign(500, 'g');
        const Report read = FromJson(ToJson(report));
        EXPECT_EQ(read.text.description.size(), kDescriptionLimit);
        EXPECT_EQ(read.system.gpu.size(), 128u);
    }

    TEST(ReportContent, NeedsATitleAndADescription) {
        EXPECT_FALSE(Complete({Kind::Bug, "Title", " \n ", {}}));
        EXPECT_FALSE(Complete({Kind::Bug, " ", "Text", {}}));
        EXPECT_TRUE(Complete({Kind::Bug, "Title", "Text", {}}));
    }

    TEST(ReportContent, IsAFormWithTheLogsAsFiles) {
        Report report = FullReport();
        report.previousLog = "the last session";
        const Form form = Encode(report);
        ASSERT_THAT(form.contentType, StartsWith("multipart/form-data; boundary="));
        const std::string boundary = form.contentType.substr(form.contentType.find('=') + 1);
        EXPECT_THAT(form.body, StartsWith("--" + boundary + "\r\n"));
        EXPECT_THAT(form.body, EndsWith("--" + boundary + "--\r\n"));
        EXPECT_THAT(form.body, HasSubstr("name=\"report\"\r\n\r\n{"));
        EXPECT_THAT(form.body, HasSubstr("name=\"log\"; filename=\"perlin.log\"\r\n"
                                         "Content-Type: text/plain\r\n\r\nlog text\r\n"));
        EXPECT_THAT(form.body, HasSubstr("name=\"previousLog\"; filename=\"perlin.prev.log\""));
    }

    TEST(ReportContent, SendsNoPartForAMissingLog) {
        Report report = FullReport();
        report.log.clear();
        EXPECT_THAT(Encode(report).body, Not(HasSubstr("perlin.log")));
        EXPECT_THAT(Encode(report).body, Not(HasSubstr("perlin.prev.log")));
    }

    TEST(ReportContent, SharingChoicesControlBothLogsAndTheWireFields) {
        const auto make = [] {
            Report report = FullReport();
            report.system.os = "TestSystem";
            report.log = "[report] " + SystemLine(report.system) +
                         "\n"
                         "[auth] signed in as ExamplePlayer\n"
                         "[perlin] connecting to private.example:19132 transport=nethernet\n"
                         "[http] GET extra-private.example/v1/join failed\n"
                         "[bedrock] chat> This is my message\n"
                         "[bedrock] settings command> exampleCommand\n"
                         "[bedrock] chat> ExamplePlayer plays on private.example:19132\n"
                         "[net] first play_status (id 2, 4 bytes) after 7 ms\n";
            report.previousLog = report.log;
            return report;
        };
        const Report original = make();
        Report defaults = original;
        ApplySharing(defaults, {});
        EXPECT_EQ(defaults, original);

        for (auto hidden : {&Sharing::systemInfo, &Sharing::log, &Sharing::playerName,
                            &Sharing::serverAddresses, &Sharing::chatAndCommands}) {
            Sharing sharing;
            sharing.*hidden = false;
            Report draft = make();
            ApplySharing(draft, sharing);
            const std::string wire = Encode(draft).body;
            EXPECT_EQ(draft.text, original.text);
            EXPECT_EQ(draft.system.version, original.system.version);
            EXPECT_EQ(draft.system.commit, original.system.commit);
            EXPECT_EQ(wire.contains("TestSystem"), sharing.systemInfo);
            EXPECT_EQ(wire.contains("filename=\"perlin.log\""), sharing.log);
            EXPECT_EQ(wire.contains("filename=\"perlin.prev.log\""), sharing.log);
            EXPECT_EQ(wire.contains("ExamplePlayer"), sharing.log && sharing.playerName);
            EXPECT_EQ(wire.contains("private.example"), sharing.log && sharing.serverAddresses);
            EXPECT_EQ(wire.contains("This is my message"), sharing.log && sharing.chatAndCommands);
            EXPECT_EQ(wire.contains("exampleCommand"), sharing.log && sharing.chatAndCommands);
            EXPECT_EQ(wire.contains("first play_status"), sharing.log);
            EXPECT_FALSE(wire.contains("extra-private.example"));
            EXPECT_EQ(draft.log, draft.previousLog);
            if (!sharing.systemInfo)
                EXPECT_EQ(draft.system,
                          (System{.version = original.system.version, .commit = original.system.commit}));
        }
    }

    TEST(ReportContent, NoLogCanEndTheForm) {
        Report report = FullReport();
        report.log = "--perlin-report--\r\n--perlin-report-13";
        const Form form = Encode(report);
        const std::string boundary = form.contentType.substr(form.contentType.find('=') + 1);
        EXPECT_THAT(report.log, Not(HasSubstr(boundary)));
    }

    TEST(ReportContent, TheLogTellsTheSystemOfItsRun) {
        const System first = FullReport().system;
        System last = first;
        last.place = "menu";
        const std::string log =
            "[report] " + SystemLine(first) + "\n[net] joined\n[report] " + SystemLine(last) + "\nend";
        EXPECT_EQ(ReadSystem(log), last);
        EXPECT_EQ(ReadSystem("[net] joined"), System{});
    }

    TEST(ReportLog, IsCompleteUpToTheLimit) {
        const std::string log(kLogLimit, 'a');
        std::istringstream in(log);
        EXPECT_EQ(ReadLog(in), log);
        std::istringstream empty;
        EXPECT_EQ(ReadLog(empty), "");
    }

    TEST(ReportLog, KeepsTheStartAndTheEndOfALongLog) {
        std::string log;
        for (int i = 0; log.size() < 3 * kLogLimit; ++i)
            log += "line " + std::to_string(i) + "\n";
        std::istringstream in(log);
        const std::string cut = ReadLog(in);
        EXPECT_LE(cut.size(), kLogLimit);
        EXPECT_GT(cut.size(), kLogLimit - 200);
        const size_t gap = cut.find("\n[... ");
        ASSERT_NE(gap, std::string::npos);
        EXPECT_GT(gap, kLogHead - 100);
        EXPECT_LT(gap, kLogHead);
        EXPECT_EQ(cut.substr(0, gap), log.substr(0, gap));
        const std::string tail = cut.substr(cut.find("...]\n") + 5);
        EXPECT_THAT(tail, StartsWith("line "));
        EXPECT_TRUE(log.ends_with("\n" + tail));
        const size_t omitted = log.size() - (gap + 1) - tail.size();
        EXPECT_THAT(cut, HasSubstr("[... " + std::to_string(omitted) + " bytes left out ...]"));
    }

    TEST(ReportLog, ACutLeavesNoHalfToken) {
        // One endless line, so that both cuts are inside a token.
        std::string log = "access_token=";
        while (log.size() < 2 * kLogLimit)
            log += "eyJhbGciOiJFUzM4NCJ9abcdefghij";
        std::istringstream in(log);
        EXPECT_THAT(ReadLog(in), Not(HasSubstr("eyJ")));
    }

    TEST(ReportTokens, AreMasked) {
        const std::string jwt = "eyJhbGciOiJFUzM4NCJ9.eyJpc3MiOiJ4In0.c2lnbmF0dXJl";
        EXPECT_EQ(Masked("[auth] got " + jwt + " ok"), "[auth] got [masked] ok");
        EXPECT_EQ(Masked("Authorization: Bearer 0123456789abcdef0123"), "Authorization: Bearer [masked]");
        EXPECT_EQ(Masked("Authorization: XBL3.0 x=12345678;" + jwt), "Authorization: XBL3.0 x=[masked]");
        EXPECT_EQ(Masked("{\"refresh_token\": \"M.C512_BAY.0.U.-abc\", \"a\": 1}"),
                  "{\"refresh_token\": \"[masked]\", \"a\": 1}");
        EXPECT_EQ(Masked("{\\\"Token\\\":\\\"0123456789abcdef01\\\"}"), "{\\\"Token\\\":\\\"[masked]\\\"}");
        EXPECT_EQ(Masked("SessionTicket=ABCDEF-0123-4567-89 done"), "SessionTicket=[masked] done");
        EXPECT_EQ(Masked("http://127.0.0.1:19140/?token=00112233445566778899 (send X-Perlin-Token: "
                         "00112233445566778899 with API requests)"),
                  "http://127.0.0.1:19140/?token=[masked] (send X-Perlin-Token: [masked] with API requests)");
        EXPECT_EQ(Masked("ticket Ew" + std::string(200, 'A') + "\n"), "ticket [masked]\n");
        EXPECT_EQ(Masked(jwt + "\n" + jwt), "[masked]\n[masked]");
    }

    TEST(ReportLog, LeavesOutWhatOthersWrote) {
        EXPECT_EQ(
            Masked("[net] one\n[chat] <Alex> hi\n[bedrock] chat> hello\n[chat] <Steve> hello\n[net] two"),
            "[net] one\n[bedrock] chat> hello\n[net] two");
        EXPECT_EQ(Masked("[chat] <Alex> only this"), "");
    }

    TEST(ReportLog, MasksPasswordsInCommands) {
        EXPECT_EQ(Masked("[bedrock] command> login hunter2\n[net] next"),
                  "[bedrock] command> login [masked]\n[net] next");
        EXPECT_EQ(Masked("[bedrock] command> /Register one one"), "[bedrock] command> /Register [masked]");
        for (const std::string line : {"[bedrock] command> gamemode creative", "[bedrock] command> login",
                                       "[bedrock] command> login ", "[bedrock] chat> how do I login here"})
            EXPECT_EQ(Masked(line), line);
    }

    TEST(ReportLog, MasksTheUserAndTheDevice) {
        EXPECT_EQ(Masked("[boot] exe dir /Users/Steve Smith/Applications"),
                  "[boot] exe dir /Users/[masked]/Applications");
        EXPECT_EQ(Masked("/home/steve: not found"), "/home/[masked]: not found");
        EXPECT_EQ(Masked("C:\\Users\\steve\\a C:/Users/steve"), "C:\\Users\\[masked]\\a C:/Users/[masked]");
        EXPECT_EQ(Masked("\"C:\\\\Users\\\\steve\""), "\"C:\\\\Users\\\\[masked]\"");
        EXPECT_EQ(Masked("model='x' deviceId=0123456789abcdef0123456789abcdef "
                         "selfSignedId=01234567-89ab-cdef-0123-456789abcdef end"),
                  "model='x' deviceId=[masked] selfSignedId=[masked] end");
    }

    TEST(ReportLog, NothingElseChanges) {
        for (
            const std::string line :
            {"[auth] multiplayer token ok", "[auth] token cache /data/Perlin/auth.json was unreadable",
             "[login] multiplayer token: iss=https://authorization.franchise.minecraft-services.net/ aud=api",
             "[auth] could not save token: /data/Library/Perlin/auth.json",
             "[net] joined play.example.net:19132 as Steve", "[auth] waiting for code ABCD1234 at link",
             "eyJ is short", "Bearer of bad news", "a\0b\x7f\xff"})
            EXPECT_EQ(Masked(line), line);
    }

    TEST(ReportLogs, TheLogOfThisRunIsWaitedForAndTheLastOneNeedsACrash) {
        const test::TempDirectory data;
        ASSERT_TRUE(file::Write(data.Path() / "perlin.log", "this run"));
        ASSERT_TRUE(file::Write(data.Path() / "perlin.prev.log", "last run"));
        const auto oldSink = logSink;
        static std::filesystem::path log;
        log = data.Path() / "perlin.log";
        logSink = [](LogLevel, std::string_view, std::string_view text) {
            std::ofstream(log, std::ios::app) << "\n" << text << "\n";
        };
        Report report;
        services::AttachLogs(report, data.Path(), {.hasLog = true});
        EXPECT_THAT(report.log, StartsWith("this run\ncopying the log"));
        EXPECT_EQ(report.previousLog, "");
        services::AttachLogs(report, data.Path(), {.hasLog = true, .lastRunCrashed = true});
        EXPECT_EQ(report.previousLog, "last run");

        // A second game has started and renamed the log of this one.
        std::filesystem::rename(log, data.Path() / "perlin.prev.log");
        ASSERT_TRUE(file::Write(log, "the other game"));
        log = data.Path() / "perlin.prev.log";
        Report late;
        services::AttachLogs(late, data.Path(), {.hasLog = true, .lastRunCrashed = true});
        EXPECT_THAT(late.log, StartsWith("this run\n"));
        EXPECT_EQ(late.previousLog, "");
        logSink = oldSink;

        Report web;
        services::AttachLogs(web, data.Path(), {});
        EXPECT_EQ(web, Report{});
    }
}
