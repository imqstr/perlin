#include "client/systems/resources/BedrockSamples.hpp"
#include "client/systems/resources/SampleDownload.hpp"
#include "client/systems/resources/SampleRevision.hpp"
#include "client/systems/resources/AssetJobs.hpp"
#include "util/ThreadPool.hpp"
#include <gtest/gtest.h>
#include <atomic>
#include <chrono>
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

    void WriteSnapshot(const fs::path& repo, const std::string& sha) {
        for (const char* file : {"resource_pack/blocks.json", "resource_pack/textures/terrain_texture.json",
                                 "metadata/vanilladata_modules/mojang-blocks.json",
                                 "resource_pack/ui/hud_screen.json", "resource_pack/textures/ui/hotbar_0.png",
                                 "behavior_pack/blocks/example.json", "resource_pack/biomes/test.json",
                                 "resource_pack/fogs/test.json", "resource_pack/particles/test.json"}) {
            const auto path = repo / file;
            fs::create_directories(path.parent_path());
            std::ofstream(path) << sha;
        }
        EXPECT_TRUE(samples::WriteRevision(repo, sha)) << "stamp failed";
    }
    template <class Predicate> void Await(Predicate ready) {
        for (int i = 0; i < 5000 && !ready(); ++i)
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        EXPECT_TRUE(ready()) << "timed out";
    }
}
namespace perlin {
    std::string LatestSamplesRevision() {
        ++checks;
        Await([] {
            return allowCheck.load();
        });
        return newSha;
    }
    bool DownloadPinnedSamples(const std::string& target, const std::string& sha, assets::Job& job,
                               bool optional) {
        EXPECT_TRUE(optional) << "unexpected blocking installation";
        ++downloads;
        job.bytes.total = 100;
        job.bytes.done = 42;
        job.stage = assets::Stage::Downloading;
        started = true;
        Await([&] {
            return allowDownload.load() || job.bytes.cancel.load();
        });
        if (job.bytes.cancel)
            return false;
        WriteSnapshot(fs::path(target) / "repo", sha);
        return true;
    }
    bool DownloadSamples(const std::string&) {
        ADD_FAILURE() << "the bundled samples are not used here";
        return false;
    }
}
TEST(SamplesRefresh, UpdatesOnlyBetweenSessions) {
    const auto root = fs::temp_directory_path() /
                      ("perlin-samples-test-" +
                       std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    const auto dir = root.string();
    WriteSnapshot(root / "repo", oldSha);
    // A legacy ready cache without a revision is still usable.
    fs::remove(root / "repo" / ".upstream-revision");
    std::ofstream(root / ".ready4").close();
    EXPECT_TRUE(BedrockSamples::Available(dir)) << "legacy cache unavailable";
    EXPECT_TRUE(BedrockSamples::Ensure(dir));
    EXPECT_EQ(checks, 0) << "warm startup performed network work";
    EXPECT_EQ(downloads, 0);
    // A complete cache marked by an older build is not downloaded again after an update.
    fs::remove(root / ".ready4");
    std::ofstream(root / ".ready3").close();
    EXPECT_TRUE(BedrockSamples::Available(dir)) << "older ready marker forced a download";
    EXPECT_TRUE(fs::exists(root / ".ready4"));
    EXPECT_TRUE(samples::WriteRevision(root / "repo", oldSha)) << "old stamp failed";
    ThreadPool workers(2);
    BedrockSamples::PrepareStartup(dir);
    EXPECT_TRUE(workers.TrySubmit([&] {
        BedrockSamples::CheckForRefresh(dir);
    }));
    Await([] {
        return checks.load() == 1;
    });
    EXPECT_EQ(BedrockSamples::GetRefreshState(), BedrockSamples::RefreshState::Checking)
        << "missing check status";
    BedrockSamples::TickRefresh(dir, true, workers);
    EXPECT_EQ(downloads, 0) << "a refresh began before the revision check finished";
    allowCheck = true;
    Await([] {
        return BedrockSamples::GetRefreshState() == BedrockSamples::RefreshState::Pending;
    });
    // An update starts straight away, in or out of the menus, and keeps going during play.
    BedrockSamples::TickRefresh(dir, false, workers);
    Await([] {
        return started.load();
    });
    EXPECT_EQ(BedrockSamples::GetRefreshState(), BedrockSamples::RefreshState::Downloading)
        << "missing download progress";
    EXPECT_EQ(assets::SamplesRefresh().bytes.done, 42);
    EXPECT_EQ(assets::SamplesRefresh().bytes.total, 100);
    BedrockSamples::TickRefresh(dir, false, workers);
    EXPECT_FALSE(assets::SamplesRefresh().bytes.cancel) << "leaving the menu cancelled the update";
    // Shutdown cancels; the next tick resumes it.
    BedrockSamples::CancelRefresh();
    workers.WaitIdle();
    EXPECT_EQ(downloads, 1) << "cancel changed live cache";
    EXPECT_EQ(samples::ReadRevision(root / "repo"), oldSha);
    EXPECT_EQ(BedrockSamples::GetRefreshState(), BedrockSamples::RefreshState::Pending)
        << "cancel was not visible as queued";
    allowDownload = true;
    BedrockSamples::TickRefresh(dir, false, workers);
    workers.WaitIdle();
    EXPECT_EQ(downloads, 2) << "retry did not stage";
    EXPECT_EQ(samples::ReadRevision(root / ".refresh" / "repo"), newSha);
    EXPECT_EQ(samples::ReadRevision(root / "repo"), oldSha) << "the update changed live palette files";
    EXPECT_EQ(BedrockSamples::GetRefreshState(), BedrockSamples::RefreshState::Staged)
        << "missing staged status";
    BedrockSamples::PrepareStartup(dir);
    EXPECT_EQ(samples::ReadRevision(root / "repo"), newSha) << "restart failed";
    EXPECT_TRUE(BedrockSamples::Available(dir));
    EXPECT_EQ(samples::ReadRevision(root / ".previous-repo"), oldSha) << "backup missing";
    EXPECT_FALSE(samples::NeedsRefresh(true, newSha, ""))
        << "offline or unchanged revision requires download";
    EXPECT_FALSE(samples::NeedsRefresh(true, newSha, newSha));
    // A previous client downloaded the same revision without fog or particles.
    fs::remove_all(root / ".previous-repo");
    fs::remove_all(root / "repo/resource_pack/fogs");
    fs::remove_all(root / "repo/resource_pack/particles");
    EXPECT_TRUE(BedrockSamples::Available(dir)) << "missing optional effects broke offline startup";
    WriteSnapshot(root / ".refresh/repo", newSha);
    BedrockSamples::PrepareStartup(dir);
    EXPECT_TRUE(fs::exists(root / "repo/resource_pack/fogs/test.json"))
        << "same revision did not upgrade a legacy rendering cache";
    EXPECT_TRUE(fs::exists(root / "repo/resource_pack/particles/test.json"));
    workers.Stop();
    fs::remove_all(root);
}
