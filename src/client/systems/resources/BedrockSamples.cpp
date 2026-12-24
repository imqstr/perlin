#include "client/systems/resources/BedrockSamples.hpp"
#include "client/systems/resources/SampleDownload.hpp"
#include "client/systems/resources/SampleRevision.hpp"
#include "client/systems/resources/AssetJobs.hpp"
#include "util/ThreadPool.hpp"
#include "util/Log.hpp"
#include <algorithm>
#include <atomic>
#include <filesystem>
#include <fstream>
#include <vector>

#ifndef PERLIN_SAMPLES_REVISION
#define PERLIN_SAMPLES_REVISION ""
#endif

namespace fs = std::filesystem;
namespace perlin {
    namespace {
        constexpr const char* kMarker = ".ready4";
        // Markers written by older builds. A complete tree they marked is still valid: a new build
        // must not download every resource again just because the marker name changed.
        constexpr const char* kLegacyMarkers[] = {".ready3", ".ready2", ".ready"};
        using RefreshState = BedrockSamples::RefreshState;
        std::atomic<RefreshState> refreshState{RefreshState::Idle};
        // Published before the release-store of Pending and then immutable.
        std::string refreshRevision;

        bool Complete(const fs::path& repo) {
            std::error_code ec;
            for (const char* name : {"resource_pack/blocks.json", "resource_pack/textures/terrain_texture.json",
                                     "metadata/vanilladata_modules/mojang-blocks.json", "resource_pack/ui/hud_screen.json",
                                     "resource_pack/textures/ui/hotbar_0.png"})
                if (!fs::is_regular_file(repo / name, ec) || fs::file_size(repo / name, ec) == 0 || ec)
                    return false;
            return fs::is_directory(repo / "behavior_pack/blocks", ec);
        }

        // Old snapshots remain playable offline. Refresh them in the background
        // even at the same revision if their download omitted rendering data.
        bool HasRenderingData(const fs::path& repo) {
            std::error_code ec;
            for (const char* dir : {"resource_pack/biomes", "resource_pack/fogs", "resource_pack/particles"})
                if (!fs::is_directory(repo / dir, ec) || fs::is_empty(repo / dir, ec) || ec)
                    return false;
            return true;
        }

        bool Cached(const fs::path& root) {
#ifdef __EMSCRIPTEN__
            return Complete(root / "repo");
#else
            std::error_code ec;
            if (!Complete(root / "repo"))
                return false;
            if (fs::is_regular_file(root / kMarker, ec) || !samples::ReadRevision(root / "repo").empty())
                return true;
            for (const char* marker : kLegacyMarkers)
                if (fs::is_regular_file(root / marker, ec)) {
                    std::ofstream(root / kMarker).close();
                    return true;
                }
            return false;
#endif
        }

        bool RemoveRefreshTree(const fs::path& path, const std::atomic<bool>& cancel) {
            std::error_code ec;
            if (!fs::exists(path, ec)) return !ec;
            std::vector<fs::path> dirs;
            for (fs::recursive_directory_iterator it(path, ec), end; !ec && it != end; it.increment(ec)) {
                if (cancel) return false;
                if (it->is_directory(ec) && !it->is_symlink(ec)) dirs.push_back(it->path());
                else if (!ec) fs::remove(it->path(), ec);
                if (ec) return false;
            }
            if (ec) return false;
            for (auto it = dirs.rbegin(); it != dirs.rend(); ++it) {
                if (cancel) return false;
                fs::remove(*it, ec);
                if (ec) return false;
            }
            if (cancel) return false;
            fs::remove(path, ec);
            return !ec;
        }

        bool StageSnapshot(const fs::path& root, const std::string& revision, assets::Job& job, bool optional) {
            const auto staging = root / ".refresh";
            std::error_code ec;
            if (job.bytes.cancel) return false;
            if (samples::ReadRevision(staging / "repo") == revision && Complete(staging / "repo") &&
                HasRenderingData(staging / "repo"))
                return true;
            // Never write any part of an optional download into the active cache.
            if (optional) {
                if (!RemoveRefreshTree(staging, job.bytes.cancel)) return false;
            } else {
                fs::remove_all(staging, ec);
                if (ec) return false;
            }
            if (job.bytes.cancel) return false;
            return DownloadPinnedSamples(staging.string(), revision, job, optional) && !job.bytes.cancel &&
                   Complete(staging / "repo") && HasRenderingData(staging / "repo") &&
                   samples::WriteRevision(staging / "repo", revision);
        }

        bool ActivateStaged(const fs::path& root) {
            const auto staged = root / ".refresh" / "repo";
            const auto revision = samples::ReadRevision(staged);
            if (revision.empty() || !Complete(staged) || !HasRenderingData(staged) ||
                (Cached(root) && revision == samples::ReadRevision(root / "repo") && HasRenderingData(root / "repo")))
                return false;
            if (!samples::Publish(root, staged)) {
                Log("samples", "could not activate staged revision {}; retaining the existing cache", revision);
                return false;
            }
            std::ofstream(root / kMarker).close();
            Log("samples", "activated samples revision {}", revision);
            return true;
        }
    }

    void BedrockSamples::PrepareStartup(const std::string& targetDir) {
#ifndef __EMSCRIPTEN__
        const fs::path root(targetDir);
        samples::Recover(root);
        ActivateStaged(root);
        const std::string cached = samples::ReadRevision(root / "repo");
        constexpr std::string_view buildRevision = PERLIN_SAMPLES_REVISION;
        if (samples::ValidRevision(buildRevision) && cached != buildRevision)
            Log("samples", "cache revision {} differs from build snapshot {}; checking upstream asynchronously",
                cached.empty() ? "untracked" : cached, buildRevision);
#endif
    }

    bool BedrockSamples::Available(const std::string& targetDir) {
        return !assets::Busy(assets::Samples()) && Cached(targetDir);
    }

    bool BedrockSamples::Ensure(const std::string& targetDir) {
        auto& job = assets::Samples();
        const fs::path root(targetDir);
        if (Cached(root)) {
            job.stage = assets::Stage::Done;
            return true;
        }
#ifdef __EMSCRIPTEN__
        job.stage = assets::Stage::Failed;
        return false;
#else
        job.stage = assets::Stage::Checking;
        const std::string upstream = LatestSamplesRevision();
        if (!upstream.empty() && StageSnapshot(root, upstream, job, false)) {
            // This is the required first-install job. No existing readers can use an incomplete cache.
            std::error_code ec;
            fs::remove_all(root / ".previous-repo", ec);
            if (!ec && ActivateStaged(root)) {
                job.stage = assets::Stage::Done;
                return true;
            }
        }
        // Legacy fallback when a commit cannot be obtained or fetched. It downloads the branch head,
        // so record that revision when it is known; an unrecorded cache would be downloaded again
        // on every launch.
        for (int attempt = 0; attempt < 3; ++attempt) {
            if (DownloadSamples(targetDir) && Complete(root / "repo")) {
                std::error_code ec;
                if (samples::ValidRevision(upstream))
                    samples::WriteRevision(root / "repo", upstream);
                else
                    fs::remove(root / "repo" / ".upstream-revision", ec);
                std::ofstream(root / kMarker).close();
                job.stage = assets::Stage::Done;
                return true;
            }
        }
        job.stage = assets::Stage::Failed;
        return false;
#endif
    }

    void BedrockSamples::CheckForRefresh(const std::string& targetDir) {
#ifndef __EMSCRIPTEN__
        auto expected = RefreshState::Idle;
        if (!refreshState.compare_exchange_strong(expected, RefreshState::Checking)) return;
        const fs::path root(targetDir);
        const std::string cached = samples::ReadRevision(root / "repo");
        const std::string upstream = LatestSamplesRevision();
        if (upstream.empty()) {
            Log("samples", "upstream revision check failed; keeping the existing cache");
            refreshState = RefreshState::CheckFailed;
            return;
        }
        if (!samples::NeedsRefresh(HasRenderingData(root / "repo"), cached, upstream)) {
            Log("samples", "cache revision {} is current", cached);
            refreshState = RefreshState::Done;
            return;
        }
        if (samples::ReadRevision(root / ".refresh" / "repo") == upstream && Complete(root / ".refresh" / "repo") &&
            HasRenderingData(root / ".refresh" / "repo")) {
            Log("samples", "samples {} already staged; restart to activate", upstream);
            refreshState = RefreshState::Staged;
            return;
        }
        refreshRevision = upstream;
        Log("samples", "upstream revision {} available; downloading it in the background", upstream);
        refreshState = RefreshState::Pending;
#endif
    }

    BedrockSamples::RefreshState BedrockSamples::GetRefreshState() {
        return refreshState.load();
    }

    void BedrockSamples::CancelRefresh() {
        if (refreshState == RefreshState::Downloading)
            assets::SamplesRefresh().bytes.cancel = true;
    }

    void BedrockSamples::TickRefresh(const std::string& targetDir, bool menu, ThreadPool& workers) {
#ifndef __EMSCRIPTEN__
        // The download runs on its own low-priority lane and never touches the active cache, so it
        // starts as soon as an update is found and keeps going in or out of the menus.
        (void)menu;
        auto expected = RefreshState::Pending;
        if (refreshState.load() != expected) return;
        auto& job = assets::SamplesRefresh();
        job.bytes.cancel = false;
        job.bytes.done = 0;
        job.bytes.total = 0;
        job.filesDone = 0;
        job.filesTotal = 0;
        job.stage = assets::Stage::Checking;
        if (!refreshState.compare_exchange_strong(expected, RefreshState::Downloading)) return;
        if (!workers.TrySubmit([targetDir] {
            const fs::path root(targetDir);
            auto& job = assets::SamplesRefresh();
            Log("samples", "downloading samples revision {}", refreshRevision);
            // Clean an old rollback tree only here, never on the render/startup thread.
            const bool staged = RemoveRefreshTree(root / ".previous-repo", job.bytes.cancel) &&
                                StageSnapshot(root, refreshRevision, job, true);
            const bool cancelled = job.bytes.cancel;
            job.stage = staged ? assets::Stage::Done : (cancelled ? assets::Stage::Idle : assets::Stage::Failed);
            if (staged) {
                Log("samples", "samples {} staged; will activate on next launch", refreshRevision);
                refreshState = RefreshState::Staged;
            } else {
                // A cancelled download (shutdown) resumes on the next tick. A network failure
                // waits until the next launch instead of looping every frame.
                if (cancelled)
                    Log("samples", "refresh interrupted; will retry");
                else
                    Log("samples", "refresh failed; keeping the existing cache and retrying next launch");
                refreshState = cancelled ? RefreshState::Pending : RefreshState::Failed;
            }
        })) {
            job.stage = assets::Stage::Idle;
            refreshState = RefreshState::Pending;
        }
#endif
    }
}
