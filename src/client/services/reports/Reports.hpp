#pragma once

#include "client/systems/diagnostics/report/CrashReport.hpp"
#include "client/systems/diagnostics/report/History.hpp"
#include "client/systems/diagnostics/report/Report.hpp"
#include "client/systems/diagnostics/report/Sender.hpp"

#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace perlin::services {
    report::System ThisBuild();

    // These block. Run them in the background.
    void AttachLogs(report::Report& report, const std::filesystem::path& dataDir, const report::Setup& setup);
    report::Outcome SendReport(const report::Report& report);
    std::optional<report::Answers> AskAnswers(const std::vector<std::string>& ids);

    report::History LoadHistory(const std::filesystem::path& dataDir);
    void SaveHistory(const report::History& history, const std::filesystem::path& dataDir);

    // Uses up what a crash of the last run left behind. Nothing is sent yet.
    crash::Decision PickUpCrash(const std::filesystem::path& dataDir, bool mayReport, int64_t now);
    void SendCrashes(const std::vector<crash::Outgoing>& crashes, const std::filesystem::path& dataDir,
                     const std::function<report::Outcome(const report::Report&)>& send);
}
