#include "client/application/ClientApplication.hpp"
#include "client/platform/crash/CrashHandler.hpp"
#include "client/services/reports/Reports.hpp"
#include "client/services/update/Updater.hpp"
#include "util/Log.hpp"
#include "util/Platform.hpp"

#include <chrono>
#include <ctime>
#include <exception>
#include <filesystem>
#include <future>
#include <memory>
#include <optional>
#include <utility>

namespace perlin {
    report::System ClientApplication::reportSystem() const {
        report::System system = services::ThisBuild();
        if (renderer) {
            system.gpu = renderer->GpuDescription();
            system.renderer = renderer->RendererName();
        }
        const GameSession* live = OwnedSession();
        system.place = !live ? "menu" : inSingleplayer ? "singleplayer" : "server";
        if (live)
            system.game = playedEdition + " " + live->Connection().gameVersion;
        return system;
    }

    report::Sender ClientApplication::CreateReportSender() {
        return report::Sender{[this](const report::Draft& draft) -> report::Sender::Job {
                                  return [report = report::Report{draft, reportSystem()},
                                          setup = reportSetup]() mutable {
                                      services::AttachLogs(report, paths::DataDir(), setup);
                                      return services::SendReport(report);
                                  };
                              },
                              [this](std::function<void()> job) {
                                  return tasks.Run(std::move(job));
                              },
                              [this](const report::Draft& draft, const std::string& id) {
                                  if (id.empty())
                                      return;
                                  reportHistory.Add(id, draft, std::time(nullptr));
                                  reportSetup.hasReports = true;
                                  services::SaveHistory(reportHistory, paths::DataDir());
                              }};
    }

    void ClientApplication::updateReports() {
        reportSender.Update();
        if (!reportAnswers.valid() ||
            reportAnswers.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
            return;
        try {
            if (const auto answers = reportAnswers.get(); answers && reportHistory.Take(*answers))
                services::SaveHistory(reportHistory, paths::DataDir());
        } catch (const std::exception& error) {
            LogError("report", "could not ask about the reports: {}", error.what());
        }
    }

    bool ClientApplication::takeReportNews() {
        if (toldReportNews || reportHistory.News(reportSetup).empty())
            return false;
        toldReportNews = true;
        return true;
    }

    void ClientApplication::startReports() {
        reportSetup.hasLog = platform::kOs != platform::Os::Web;
        reportSetup.detectsCrashes = platform::kDetectsCrashes;
        reportSetup.build = update::BuildNumber();
        reportSetup.updates = update::Supported() && options.autoUpdate;
        const std::filesystem::path dataDir = paths::DataDir();
        reportHistory = services::LoadHistory(dataDir);
        reportSetup.hasReports = !reportHistory.Reports().empty();
        if (!IsPlayed(args))
            return;
        if (reportSetup.hasReports) {
            auto question = std::make_shared<std::packaged_task<std::optional<report::Answers>()>>(
                [ids = reportHistory.Ids()] {
                    return services::AskAnswers(ids);
                });
            reportAnswers = question->get_future();
            if (!tasks.Run([question] {
                    (*question)();
                }))
                reportAnswers = {};
        }
        if (!platform::kDetectsCrashes)
            return;
        crash::Decision last = services::PickUpCrash(dataDir, options.sendCrashReports, std::time(nullptr));
        reportSetup.lastRunCrashed = last.crashed;
        if (last.crashed)
            Log("report", "the last run crashed, {} crash reports to send", last.outgoing.size());
        if (!last.outgoing.empty())
            tasks.Run([crashes = std::move(last.outgoing), dataDir] {
                services::SendCrashes(crashes, dataDir, services::SendReport);
            });
    }

    // The report of a crash reads these lines from the log.
    void ClientApplication::logReportSystem() {
        const auto now = Clock::now();
        if (now < nextSystemCheck)
            return;
        nextSystemCheck = now + std::chrono::seconds(1);
        report::System system = reportSystem();
        if (system == loggedSystem)
            return;
        Log("report", "{}", report::SystemLine(system));
        loggedSystem = std::move(system);
    }
}
