#include "client/application/ClientApplication.hpp"
#include "client/platform/crash/CrashHandler.hpp"
#include "client/services/reports/Reports.hpp"
#include "util/Log.hpp"
#include "util/Platform.hpp"

#include <chrono>
#include <ctime>
#include <filesystem>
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
                              }};
    }

    void ClientApplication::startReports() {
        reportSetup.hasLog = platform::kOs != platform::Os::Web;
        reportSetup.detectsCrashes = platform::kDetectsCrashes;
        if (!platform::kDetectsCrashes || !IsPlayed(args))
            return;
        const std::filesystem::path dataDir = paths::DataDir();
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
