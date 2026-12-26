#include "client/services/reports/Reports.hpp"
#include "client/systems/diagnostics/report/LogText.hpp"
#include "network/http/Http.hpp"
#include "util/FileIo.hpp"
#include "util/JsonValue.hpp"
#include "util/Log.hpp"
#include "util/SystemInfo.hpp"
#include "util/Version.hpp"

#include <chrono>
#include <fstream>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>

#ifndef PERLIN_BUG_REPORT_URL
#define PERLIN_BUG_REPORT_URL ""
#endif
#ifndef PERLIN_REPORT_ANSWERS_URL
#define PERLIN_REPORT_ANSWERS_URL ""
#endif
#ifndef PERLIN_REPORT_COMMIT
#define PERLIN_REPORT_COMMIT ""
#endif

namespace perlin::services {
    namespace {
        namespace fs = std::filesystem;
        using namespace std::chrono_literals;

        constexpr const char* kLogFile = "perlin.log";
        constexpr const char* kPreviousLogFile = "perlin.prev.log";
        constexpr const char* kStoredFile = "crash-report.stored";
        constexpr const char* kHistoryFile = "crash-reports.json";
        constexpr const char* kReportsFile = "reports.json";
        constexpr int kTimeoutSeconds = 20, kAnswerSeconds = 10;

        struct Address {
            std::string host, path;
        };
        std::optional<Address> Split(std::string_view address) {
            constexpr std::string_view scheme = "https://";
            const size_t path = address.find('/', scheme.size());
            if (!address.starts_with(scheme) || path == std::string_view::npos)
                return std::nullopt;
            return Address{std::string(address.substr(scheme.size(), path - scheme.size())),
                           std::string(address.substr(path))};
        }

        std::string TakeFile(const fs::path& path) {
            const std::string content = file::Read(path);
            std::error_code error;
            fs::remove(path, error);
            return content;
        }

        bool EndHolds(const fs::path& path, std::string_view line) {
            constexpr std::streamoff searched = 64 * 1024;
            std::ifstream in(path, std::ios::binary | std::ios::ate);
            in.seekg(std::max<std::streamoff>(0, in.tellg() - searched));
            std::string end;
            file::ReadRest(in, end);
            return end.contains(line);
        }

        // Another thread writes the log, and a second game that starts renames it.
        fs::path FindFlushedLog(const fs::path& dataDir) {
            const auto now = std::chrono::steady_clock::now().time_since_epoch().count();
            const std::string line = "copying the log for a report (" + std::to_string(now) + ")";
            Log("report", "{}", line);
            for (int attempt = 0; attempt < 50; ++attempt) {
                for (const char* name : {kLogFile, kPreviousLogFile})
                    if (EndHolds(dataDir / name, line))
                        return dataDir / name;
                std::this_thread::sleep_for(20ms);
            }
            LogWarn("report", "the log of this run did not arrive");
            return {};
        }
    }

    report::System ThisBuild() {
        static const report::System build{
            .version = kVersion, .commit = PERLIN_REPORT_COMMIT, .os = sysinfo::OsName()};
        return build;
    }

    void AttachLogs(report::Report& report, const fs::path& dataDir, const report::Setup& setup) {
        if (!setup.hasLog)
            return;
        const fs::path log = FindFlushedLog(dataDir);
        report.log = report::ReadLog(log);
        if (setup.lastRunCrashed && log.filename() == kLogFile)
            report.previousLog = report::ReadLog(dataDir / kPreviousLogFile);
    }

    report::Outcome SendReport(const report::Report& report, const report::Sharing& sharing) {
        const auto server = Split(PERLIN_BUG_REPORT_URL);
        if (!server)
            return {{}, report::Failure::Gone};
        const report::Form form = [&] {
            if (sharing == report::Sharing{})
                return report::Encode(report);
            report::Report shared = report;
            report::ApplySharing(shared, sharing);
            return report::Encode(shared);
        }();
        const http::Response answer =
            http::Request(server->host, 443, true, "POST", server->path, form.body, form.contentType,
                          {{"User-Agent", "Perlin"}}, kTimeoutSeconds);
        const report::Outcome outcome = report::ReadAnswer(answer.status, answer.body);
        if (outcome.failure == report::Failure::None)
            Log("report", "sent as {}", outcome.id);
        else
            LogWarn("report", "not sent: {} (status {}) {}", report::TextOf(outcome.failure).english,
                    answer.status, answer.error);
        return outcome;
    }

    bool DeleteReport(const report::Past& report) {
        const auto server = Split(PERLIN_BUG_REPORT_URL);
        if (!server)
            return false;
        json::Value question = json::Value::MakeObject();
        question.Set("id", json::Value(report.id));
        question.Set("key", json::Value(report.key));
        const http::Response answer =
            http::Request(server->host, 443, true, "DELETE", server->path, question.Dump(),
                          "application/json", {{"User-Agent", "Perlin"}}, kTimeoutSeconds);
        if (answer.status == 200)
            Log("report", "deleted {}", report.id);
        else
            LogWarn("report", "could not delete {} (status {}) {}", report.id, answer.status, answer.error);
        return answer.status == 200;
    }

    // Everybody gets the same file, so nobody learns whose reports they are.
    std::optional<report::Answers> FetchAnswers() {
        const auto file = Split(PERLIN_REPORT_ANSWERS_URL);
        if (!file)
            return std::nullopt;
        const http::Response answer = http::Request(file->host, 443, true, "GET", file->path, {}, {},
                                                    {{"User-Agent", "Perlin"}}, kAnswerSeconds);
        auto answers = report::ReadAnswers(answer.status, answer.body);
        if (!answers)
            LogWarn("report", "could not get the answers to reports (status {}) {}", answer.status,
                    answer.error);
        return answers;
    }

    report::History LoadHistory(const fs::path& dataDir) {
        return report::History::FromJson(file::Read(dataDir / kReportsFile));
    }

    void SaveHistory(const report::History& history, const fs::path& dataDir) {
        if (!file::Write(dataDir / kReportsFile, history.ToJson()))
            LogWarn("report", "could not write {}", kReportsFile);
    }

    crash::Decision PickUpCrash(const fs::path& dataDir, bool mayReport, int64_t now) {
        crash::Remains remains{.marker = TakeFile(dataDir / crash::kMarkerFile),
                               .stored = TakeFile(dataDir / kStoredFile)};
        if (remains.marker.empty() && remains.stored.empty())
            return {};
        remains.history = file::Read(dataDir / kHistoryFile);
        if (!remains.marker.empty())
            remains.previousLog = report::ReadLog(dataDir / kPreviousLogFile);
        crash::Decision decision = crash::Decide(remains, mayReport, now);
        // Without a history the same crash could be sent at every start.
        if (!decision.outgoing.empty() && !file::Write(dataDir / kHistoryFile, decision.history))
            decision.outgoing.clear();
        return decision;
    }

    std::vector<std::pair<report::Draft, report::Outcome>>
    SendCrashes(const std::vector<crash::Outgoing>& crashes, const fs::path& dataDir,
                const std::function<report::Outcome(const report::Report&)>& send) {
        std::vector<std::pair<report::Draft, report::Outcome>> arrived;
        for (const crash::Outgoing& crash : crashes) {
            const report::Outcome outcome = send(crash.report);
            if (outcome.failure == report::Failure::None)
                arrived.emplace_back(crash.report.text, outcome);
            if (outcome.failure == report::Failure::Offline && !crash.lastTry)
                file::Write(dataDir / kStoredFile, crash::StoreForLater(crash));
        }
        return arrived;
    }
}
