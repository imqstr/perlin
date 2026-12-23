#include "client/features/replay/Studio.hpp"
#include "client/systems/replay/ExportLimits.hpp"
#include "client/systems/replay/Ffmpeg.hpp"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include "util/Log.hpp"

namespace perlin::replay {
    namespace {
        constexpr size_t kMaxPathBytes = 4096;
        constexpr size_t kMaxMarkerBytes = 1024;
        constexpr size_t kMaxTrackKeys = 10'000;
        constexpr unsigned kMaxJobsPerPump = 64;

        bool TracksFit(const abi::ReplayTimelineData& timeline) {
            return timeline.camera.size() <= kMaxTrackKeys && timeline.speed.size() <= kMaxTrackKeys &&
                   timeline.timeOfDay.size() <= kMaxTrackKeys;
        }

        bool Finite(double n) {
            return std::isfinite(n);
        }
        bool ValidInterpolation(abi::ReplayInterpolation i) {
            return i >= abi::ReplayInterpolation::Smooth && i <= abi::ReplayInterpolation::EaseInOut;
        }
        bool ValidTime(double t, double duration) {
            return Finite(t) && t >= 0 && t <= duration;
        }
        bool SafePath(const std::string& p) {
            return !p.empty() && p.size() <= kMaxPathBytes && p.find('\0') == std::string::npos;
        }
        template <class Keys> std::string CloseKeys(const char* track, const Keys& keys) {
            std::vector<double> times;
            for (const auto& key : keys)
                times.push_back(key.timeMs);
            return CloseKeyError(track, std::move(times));
        }
        std::string CloseKeys(const abi::ReplayTimelineData& data) {
            std::string error = CloseKeys("Camera", data.camera);
            if (error.empty())
                error = CloseKeys("Speed", data.speed);
            return error.empty() ? CloseKeys("Time of day", data.timeOfDay) : error;
        }
        bool ValidTimeline(const abi::ReplayTimelineData& data, double duration, Timeline& out) {
            if (!TracksFit(data))
                return false;
            for (const auto& k : data.camera) {
                if (!ValidTime(k.timeMs, duration) || !ValidInterpolation(k.interpolation) || !Finite(k.x) ||
                    !Finite(k.y) || !Finite(k.z) || std::abs(k.x) > 3e7 || std::abs(k.y) > 3e7 ||
                    std::abs(k.z) > 3e7 || !Finite(k.yaw) || !Finite(k.pitch) || !Finite(k.roll) ||
                    !Finite(k.fov) || k.fov < 1 || k.fov > 170 || std::abs(k.pitch) > 90)
                    return false;
                out.SetCamera({k.timeMs, k.x, k.y, k.z, k.yaw, k.pitch, k.roll, k.fov,
                               static_cast<Interp>(k.interpolation)});
            }
            for (const auto& k : data.speed) {
                if (!ValidTime(k.timeMs, duration) || !ValidInterpolation(k.interpolation) ||
                    !Finite(k.value) || k.value < 0.01f || k.value > 64.0f)
                    return false;
                out.SetSpeed({k.timeMs, k.value, static_cast<Interp>(k.interpolation)});
            }
            for (const auto& k : data.timeOfDay) {
                if (!ValidTime(k.timeMs, duration) || !ValidInterpolation(k.interpolation) ||
                    !Finite(k.value) || k.value < 0 || k.value > 24000)
                    return false;
                out.SetTimeOfDay({k.timeMs, k.value, static_cast<Interp>(k.interpolation)});
            }
            out.freezeTimeOfDay = data.freezeTimeOfDay;
            return true;
        }
        abi::ReplayTimelineData DescribeTimeline(const Timeline& timeline) {
            abi::ReplayTimelineData out;
            out.freezeTimeOfDay = timeline.freezeTimeOfDay;
            for (const auto& k : timeline.camera)
                out.camera.push_back({k.tMs, k.x, k.y, k.z, k.yaw, k.pitch, k.roll, k.fov,
                                      static_cast<abi::ReplayInterpolation>(k.interp)});
            for (const auto& k : timeline.speed)
                out.speed.push_back({k.tMs, k.value, static_cast<abi::ReplayInterpolation>(k.interp)});
            for (const auto& k : timeline.timeOfDay)
                out.timeOfDay.push_back({k.tMs, k.value, static_cast<abi::ReplayInterpolation>(k.interp)});
            return out;
        }
    }

    uint64_t Studio::SubmitAutomation(const abi::ReplayActionData& request, const std::string& owner) {
        const auto& settings = request.exportSettings;
        if (settings.container.size() > 64 || settings.codec.size() > 64 ||
            settings.outputDir.size() > kMaxPathBytes || settings.nameTemplate.size() > 1024 ||
            settings.preset.size() > 64 || settings.pixelFormat.size() > 64)
            return 0;
        if (!TracksFit(request.timeline) || request.path.size() > kMaxPathBytes ||
            request.marker.size() > kMaxMarkerBytes)
            return 0;
        return automationJobs.Submit(owner, request);
    }
    std::optional<abi::ReplayCommandInfo> Studio::AutomationResult(uint64_t ticket,
                                                                   const std::string& owner) const {
        return automationJobs.Get(owner, ticket);
    }
    abi::ReplayStateInfo Studio::AutomationState() const {
        std::lock_guard lock(automationMutex);
        return automationState;
    }
    abi::ReplayTimelineData Studio::AutomationTimeline() const {
        std::lock_guard lock(automationMutex);
        return automationTimeline;
    }
    void Studio::PublishAutomation() {
        abi::ReplayStateInfo s;
        s.recording = replayCtl.Recording();
        if (s.recording) {
            s.recordingMs = replayCtl.RecordingMs();
            s.recordingBytes = replayCtl.RecordingBytes();
        }
        s.playing = replayCtl.Playing();
        if (s.playing) {
            s.path = replayCtl.Path();
            s.timeMs = replayCtl.TimeMs();
            s.durationMs = replayCtl.DurationMs();
            s.speed = replayCtl.Speed();
            s.paused = replayCtl.Paused();
            s.seeking = replayCtl.SeekPending();
            s.atEnd = replayCtl.AtEnd();
            s.cameraMode = static_cast<abi::ReplayCameraMode>(replayCtl.cameraMode);
        }
        s.exportState = automationExportState;
        s.framesWritten = static_cast<uint64_t>(std::max(0LL, exportJob.written.load()));
        s.framesTotal = static_cast<uint64_t>(std::max(0LL, exportJob.total));
        s.exportPath = exportJob.outPath;
        s.exportError = lastExportError;
        s.lastRecordingPath = lastRecordingPath;
        s.recordingError = recordingError;
        auto data = s.playing ? DescribeTimeline(timeline) : abi::ReplayTimelineData{};
        std::lock_guard lock(automationMutex);
        automationState = std::move(s);
        automationTimeline = std::move(data);
    }
    void Studio::PumpAutomation() {
        bool processed = false;
        for (unsigned i = 0; i < kMaxJobsPerPump; ++i) {
            auto job = automationJobs.Take();
            if (!job)
                break;
            processed = true;
            const auto& [ticket, req] = *job;
            abi::ReplayCommandInfo result;
            try {
                result = ExecuteAutomation(ticket, req);
            } catch (const std::exception& e) {
                result = {ticket, true, false, e.what(), {}};
            } catch (...) {
                result = {ticket, true, false, "Unexpected replay automation error", {}};
            }
            automationJobs.Complete(ticket, std::move(result));
        }
        if (processed)
            PublishAutomation();
    }

    bool Studio::OpenAutomationReplay(const std::string& path, std::string& error) {
        if (!SafePath(path) || exportJob.active || replayCtl.Recording()) {
            error = "Invalid path, or a recording/export is active";
            return false;
        }
        if (replayCtl.Playing()) {
            error = "Close the current replay before opening another";
            return false;
        }
        std::error_code ec;
        if (!std::filesystem::is_regular_file(path, ec)) {
            error = "Replay file not found";
            return false;
        }
        StartPlayback(path);
        if (!replayCtl.Playing()) {
            error = "Could not open replay (invalid or unsupported archive)";
            return false;
        }
        return true;
    }

    bool Studio::StartAutomationExport(const ExportConfig& cfg, bool screenshot, std::string& error) {
        if (!replayCtl.Playing() || !session || !renderer || exportJob.active) {
            error = "Open a replay first; only one export can run at a time";
            return false;
        }
        if (!Finite(cfg.fps) || cfg.fps < 0.1 || cfg.fps > kMaxExportFps || cfg.width < kMinExportSide ||
            cfg.height < kMinExportSide || cfg.width > kMaxExportSide || cfg.height > kMaxExportSide ||
            cfg.ssaa < 1 || cfg.ssaa > kMaxExportSsaa || cfg.width * cfg.ssaa > kMaxExportSide ||
            cfg.height * cfg.ssaa > kMaxExportSide || !Finite(cfg.customStartSec) ||
            !Finite(cfg.customEndSec) || !ffmpeg::FindContainer(cfg.container)) {
            error = "Invalid export settings";
            return false;
        }
        if (!exportUi.catQueried) {
            exportUi.catQueried = true;
            exportUi.cat = ffmpeg::QueryPreferred();
        }
        // Do not silently substitute the legacy AVI format.
        if (!screenshot && !exportUi.cat.available && cfg.container != "builtin" && cfg.container != "png") {
            error = "Requested format requires FFmpeg; choose builtin AVI or PNG sequence";
            return false;
        }
        exportUi.status.clear();
        if (!ExportStart({cfg, screenshot})) {
            error = exportUi.status.empty() ? "Export could not be started" : exportUi.status;
            automationExportState = abi::ReplayExportState::Failed;
            lastExportError = error;
            return false;
        }
        return true;
    }

    bool Studio::StartShot(const RenderShot& shot, ExportConfig cfg, std::string& error) {
        if (!replayCtl.Playing() || exportJob.active) {
            error = "Open a replay first; only one export can run at a time";
            return false;
        }
        if (shot.endMs > replayCtl.DurationMs()) {
            error = "It ends after the replay, which lasts " + std::to_string(replayCtl.DurationMs() / 1000) +
                    " seconds";
            return false;
        }
        if (!projectTimeline)
            projectTimeline = timeline;
        timeline = shot.timeline;
        timeline.scene = projectTimeline->scene;
        replayCtl.cameraMode = timeline.camera.empty() ? CameraMode::Follow : CameraMode::Keyframes;
        cfg.range = RangeMode::Custom;
        cfg.customStartSec = shot.startMs / 1000;
        cfg.customEndSec = shot.endMs / 1000;
        cfg.nameTemplate = shot.name;
        return StartAutomationExport(cfg, false, error);
    }

    void Studio::FinishShots() {
        if (projectTimeline)
            timeline = std::move(*projectTimeline);
        projectTimeline.reset();
    }

    abi::ReplayCommandInfo Studio::ExecuteAutomation(uint64_t ticket, const abi::ReplayActionData& req) {
        abi::ReplayCommandInfo result{ticket, true, false, {}, {}};
        const auto fail = [&](const std::string& message) {
            result.message = message;
            return result;
        };
        using A = abi::ReplayAction;
        if (exportJob.active && req.action != A::ExportCancel)
            return fail("An export is active");
        switch (req.action) {
        case A::RecordStart:
            if (replayCtl.Recording())
                return fail("Already recording");
            ToggleRecording(true);
            if (!replayCtl.Recording())
                return fail(recordingError);
            break;
        case A::RecordStop:
            if (!replayCtl.Recording())
                return fail("Not recording");
            FinishRecording("requested by automation");
            if (!recordingError.empty())
                return fail(recordingError);
            result.outputPath = lastRecordingPath;
            break;
        case A::Open:
            if (!OpenAutomationReplay(req.path, result.message))
                return result;
            result.outputPath = replayCtl.Path();
            break;
        case A::Close:
            if (!replayCtl.Playing() || !hud)
                return fail("No ready replay to close");
            ExitPlayback(*hud);
            break;
        case A::Seek:
            if (!replayCtl.Playing() || !ValidTime(req.timeMs, replayCtl.DurationMs()))
                return fail("Invalid replay seek time");
            replayCtl.Seek(req.timeMs);
            break;
        case A::Transport:
            if (!replayCtl.Playing() || !Finite(req.speed) || req.speed < 0.01 || req.speed > 64 ||
                req.cameraMode < abi::ReplayCameraMode::Free ||
                req.cameraMode > abi::ReplayCameraMode::Keyframes)
                return fail("Invalid playback settings");
            replayUi.baseSpeed = req.speed;
            replayCtl.SetSpeed(req.speed);
            replayCtl.SetPaused(req.paused);
            replayCtl.cameraMode = static_cast<CameraMode>(req.cameraMode);
            break;
        case A::SetTimeline: {
            Timeline next;
            if (!replayCtl.Playing() || !ValidTimeline(req.timeline, replayCtl.DurationMs(), next))
                return fail("Invalid keyframes or no replay open");
            if (const std::string error = CloseKeys(req.timeline); !error.empty())
                return fail(error);
            timeline = std::move(next);
            timelineDirty = true;
            if (!timeline.camera.empty())
                replayCtl.cameraMode = CameraMode::Keyframes;
            break;
        }
        case A::SaveTimeline: {
            if (!replayCtl.Playing())
                return fail("No replay open");
            std::string error;
            if (!replayCtl.SaveArchiveFile("editor.json", timeline.ToJson(), error))
                return fail(error);
            timelineDirty = false;
            break;
        }
        case A::ExportStart: {
            const auto& x = req.exportSettings;
            ExportConfig cfg;
            if (!x.container.empty())
                cfg.container = x.container;
            if (!x.codec.empty())
                cfg.codec = x.codec;
            cfg.width = x.width;
            cfg.height = x.height;
            cfg.fps = x.fps;
            cfg.crf = x.crf;
            cfg.bitrateKbps = x.bitrateKbps;
            cfg.ssaa = x.ssaa;
            cfg.hideGui = x.hideGui;
            cfg.transparent = x.transparent;
            cfg.outputDir = x.outputDir;
            cfg.preset = x.preset;
            cfg.pixelFormat = x.pixelFormat;
            if (!x.nameTemplate.empty())
                cfg.nameTemplate = x.nameTemplate;
            if (x.crf < 0 || x.crf > kMaxExportCrf || x.bitrateKbps < 0 ||
                x.bitrateKbps > kMaxExportBitrateKbps || x.outputDir.size() > kMaxPathBytes ||
                x.nameTemplate.size() > 512 || x.preset.size() > 128 || x.pixelFormat.size() > 128 ||
                x.outputDir.find('\0') != std::string::npos || x.nameTemplate.find('\0') != std::string::npos)
                return fail("Invalid encoder settings");
            if (x.startMs != -1 || x.endMs != -1) {
                if (!ValidTime(x.startMs, replayCtl.DurationMs()) ||
                    !ValidTime(x.endMs, replayCtl.DurationMs()) || x.endMs <= x.startMs)
                    return fail("Invalid export range");
                cfg.range = RangeMode::Custom;
                cfg.customStartSec = x.startMs / 1000;
                cfg.customEndSec = x.endMs / 1000;
            }
            if (!StartAutomationExport(cfg, x.screenshot, result.message))
                return result;
            result.outputPath = exportJob.outPath;
            break;
        }
        case A::ExportCancel:
            if (!exportJob.active)
                return fail("No export running");
            ExportFinish(true, "");
            break;
        case A::MarkerAdd:
            if (req.marker.empty() || req.marker.size() > kMaxMarkerBytes)
                return fail("Invalid marker name");
            if (replayCtl.Recording())
                replayCtl.AddMarker(req.marker);
            else if (replayCtl.Playing() && ValidTime(req.timeMs, replayCtl.DurationMs())) {
                replayCtl.AddPlaybackMarker(req.marker, static_cast<uint32_t>(req.timeMs));
                replayUi.dirty = true;
            } else
                return fail("No recording or valid playback marker time");
            break;
        default:
            return fail("Unknown replay action");
        }
        result.success = true;
        return result;
    }
}
