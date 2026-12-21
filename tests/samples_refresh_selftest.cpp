#include "client/systems/resources/BedrockSamples.hpp"
#include "client/systems/resources/SampleDownload.hpp"
#include "client/systems/resources/SampleRevision.hpp"
#include "client/systems/resources/AssetJobs.hpp"
#include "util/ThreadPool.hpp"
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <thread>

namespace fs = std::filesystem;
using namespace perlin;
namespace {
    const std::string oldSha(40, 'a'), newSha(40, 'b');
    std::atomic<int> checks{0}, downloads{0};
    std::atomic<bool> allowCheck{false}, started{false}, allowDownload{false};
    void Require(bool ok, const char* message) {
        if (!ok) { std::fprintf(stderr, "%s\n", message); std::abort(); }
    }
    void WriteSnapshot(const fs::path& repo, const std::string& sha) {
        for (const char* file : {"resource_pack/blocks.json", "resource_pack/textures/terrain_texture.json",
                                 "metadata/vanilladata_modules/mojang-blocks.json", "resource_pack/ui/hud_screen.json",
                                 "resource_pack/textures/ui/hotbar_0.png", "behavior_pack/blocks/example.json",
                                 "resource_pack/biomes/test.json", "resource_pack/fogs/test.json",
                                 "resource_pack/particles/test.json"}) {
            const auto path = repo / file;
            fs::create_directories(path.parent_path());
            std::ofstream(path) << sha;
        }
        Require(samples::WriteRevision(repo, sha), "stamp failed");
    }
    template<class Predicate> void Await(Predicate ready) {
        for (int i = 0; i < 5000 && !ready(); ++i)
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        Require(ready(), "timed out");
    }
}
namespace perlin {
    std::string LatestSamplesRevision() {
        ++checks;
        Await([] { return allowCheck.load(); });
        return newSha;
    }
    bool DownloadPinnedSamples(const std::string& target, const std::string& sha, assets::Job& job, bool optional) {
        Require(optional, "unexpected blocking installation");
        ++downloads;
        job.bytes.total = 100;
        job.bytes.done = 42;
        job.stage = assets::Stage::Downloading;
        started = true;
        Await([&] { return allowDownload.load() || job.bytes.cancel.load(); });
        if (job.bytes.cancel) return false;
        WriteSnapshot(fs::path(target) / "repo", sha);
        return true;
    }
    bool DownloadSamples(const std::string&) { std::abort(); }
}
int main() {
    const auto root = fs::temp_directory_path() / ("perlin-samples-test-" + std::to_string(
        std::chrono::steady_clock::now().time_since_epoch().count()));
    const auto dir = root.string();
    WriteSnapshot(root / "repo", oldSha);
    // A legacy ready cache without a revision is still usable.
    fs::remove(root / "repo" / ".upstream-revision");
    std::ofstream(root / ".ready4").close();
    Require(BedrockSamples::Available(dir) && BedrockSamples::Ensure(dir), "legacy cache unavailable");
    Require(checks == 0 && downloads == 0, "warm startup performed network work");
    // A complete cache marked by an older build is not downloaded again after an update.
    fs::remove(root / ".ready4");
    std::ofstream(root / ".ready3").close();
    Require(BedrockSamples::Available(dir) && fs::exists(root / ".ready4"), "older ready marker forced a download");
    Require(samples::WriteRevision(root / "repo", oldSha), "old stamp failed");
    ThreadPool workers(2);
    BedrockSamples::PrepareStartup(dir);
    Require(workers.TrySubmit([&] { BedrockSamples::CheckForRefresh(dir); }), "check submit failed");
    Await([] { return checks.load() == 1; });
    Require(BedrockSamples::GetRefreshState() == BedrockSamples::RefreshState::Checking, "missing check status");
    BedrockSamples::TickRefresh(dir, true, workers);
    Require(downloads == 0, "a refresh began before the revision check finished");
    allowCheck = true;
    Await([] { return BedrockSamples::GetRefreshState() == BedrockSamples::RefreshState::Pending; });
    // An update starts straight away, in or out of the menus, and keeps going during play.
    BedrockSamples::TickRefresh(dir, false, workers);
    Await([] { return started.load(); });
    Require(BedrockSamples::GetRefreshState() == BedrockSamples::RefreshState::Downloading &&
                assets::SamplesRefresh().bytes.done == 42 && assets::SamplesRefresh().bytes.total == 100, "missing download progress");
    BedrockSamples::TickRefresh(dir, false, workers);
    Require(!assets::SamplesRefresh().bytes.cancel, "leaving the menu cancelled the update");
    // Shutdown cancels; the next tick resumes it.
    BedrockSamples::CancelRefresh();
    workers.WaitIdle();
    Require(downloads == 1 && samples::ReadRevision(root / "repo") == oldSha, "cancel changed live cache");
    Require(BedrockSamples::GetRefreshState() == BedrockSamples::RefreshState::Pending, "cancel was not visible as queued");
    allowDownload = true;
    BedrockSamples::TickRefresh(dir, false, workers);
    workers.WaitIdle();
    Require(downloads == 2 && samples::ReadRevision(root / ".refresh" / "repo") == newSha,
            "retry did not stage");
    Require(samples::ReadRevision(root / "repo") == oldSha, "the update changed live palette files");
    Require(BedrockSamples::GetRefreshState() == BedrockSamples::RefreshState::Staged, "missing staged status");
    BedrockSamples::PrepareStartup(dir);
    Require(samples::ReadRevision(root / "repo") == newSha && BedrockSamples::Available(dir), "restart failed");
    Require(samples::ReadRevision(root / ".previous-repo") == oldSha, "backup missing");
    Require(!samples::NeedsRefresh(true, newSha, "") && !samples::NeedsRefresh(true, newSha, newSha),
            "offline or unchanged revision requires download");
    // A previous client downloaded the same revision without fog or particles.
    fs::remove_all(root / ".previous-repo");
    fs::remove_all(root / "repo/resource_pack/fogs");
    fs::remove_all(root / "repo/resource_pack/particles");
    Require(BedrockSamples::Available(dir), "missing optional effects broke offline startup");
    WriteSnapshot(root / ".refresh/repo", newSha);
    BedrockSamples::PrepareStartup(dir);
    Require(fs::exists(root / "repo/resource_pack/fogs/test.json") &&
                fs::exists(root / "repo/resource_pack/particles/test.json"),
            "same revision did not upgrade a legacy rendering cache");
    workers.Stop();
    fs::remove_all(root);
    std::puts("warm startup, legacy markers, nonblocking check, background download, cancellation, staging and activation passed");
}
