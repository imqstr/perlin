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
#include <type_traits>
#include <utility>

namespace perlin {
    namespace {
        // Gives back an empty future when the game is closing.
        template <typename Tasks, typename Job> auto InBackground(Tasks& tasks, Job job) {
            auto task = std::make_shared<std::packaged_task<std::invoke_result_t<Job>()>>(std::move(job));
            auto result = task->get_future();
            const bool accepted = tasks.Run([task] {
                (*task)();
            });
            return accepted ? std::move(result) : decltype(result)();
        }

        template <typename T> std::optional<T> Take(std::future<T>& result) {
            if (!result.valid() || result.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
                return std::nullopt;
            try {
                return result.get();
            } catch (const std::exception& error) {
                LogError("report", "a job failed: {}", error.what());
                return T{};
            }
        }
    }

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
                                  return [report = report::Report{draft, reportSystem()}, setup = reportSetup,
                                          sharing = options.reportSharing]() mutable {
                                      setup.hasLog &= sharing.log;
                                      services::AttachLogs(report, paths::DataDir(), setup);
                                      return services::SendReport(report, sharing);
                                  };
                              },
                              [this](std::function<void()> job) {
                                  return tasks.Run(std::move(job));
                              },
                              [this](const report::Draft& draft, const report::Outcome& sent) {
                                  rememberReport(draft, sent);
                              }};
    }

    void ClientApplication::rememberReport(const report::Draft& draft, const report::Outcome& sent) {
        if (sent.id.empty())
            return;
        reportHistory.Add(sent, draft, std::time(nullptr));
        reportSetup.hasReports = true;
        services::SaveHistory(reportHistory, paths::DataDir());
    }

    void ClientApplication::updateReports() {
        reportSender.Update();
        if (const auto crashes = Take(sentCrashes))
            for (const auto& [draft, sent] : *crashes)
                rememberReport(draft, sent);
        if (const auto answers = Take(reportAnswers); answers && *answers && reportHistory.Take(**answers))
            services::SaveHistory(reportHistory, paths::DataDir());
        deleteReports();
    }

    void ClientApplication::deleteReports() {
        if (const auto deleted = Take(reportDeletion)) {
            deletionFailed = !*deleted;
            if (*deleted) {
                reportHistory.Remove(deletingReport);
                reportSetup.hasReports = !reportHistory.Reports().empty();
                services::SaveHistory(reportHistory, paths::DataDir());
            }
        }
        const report::Past* next = reportHistory.ToDelete();
        if (!next || reportDeletion.valid() || deletionFailed || !IsPlayed(args))
            return;
        deletingReport = next->id;
        reportDeletion = InBackground(tasks, [report = *next] {
            return services::DeleteReport(report);
        });
        deletionFailed = !reportDeletion.valid();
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
        if (reportSetup.hasReports)
            reportAnswers = InBackground(tasks, services::FetchAnswers);
        if (!platform::kDetectsCrashes)
            return;
        crash::Decision last = services::PickUpCrash(dataDir, options.sendCrashReports, std::time(nullptr));
        reportSetup.lastRunCrashed = last.crashed;
        if (last.crashed)
            Log("report", "the last run crashed, {} crash reports to send", last.outgoing.size());
        if (!last.outgoing.empty())
            sentCrashes = InBackground(
                tasks, [crashes = std::move(last.outgoing), dataDir, sharing = options.reportSharing] {
                    return services::SendCrashes(crashes, dataDir, [&](const report::Report& report) {
                        return services::SendReport(report, sharing);
                    });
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
