#include "client/systems/diagnostics/Benchmark.hpp"
#include "util/JsonText.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <iterator>
#include <numbers>
#include <numeric>

namespace perlin::bench {
    namespace {
        double Percentile(const std::vector<double>& sorted, double fraction) {
            if (sorted.empty())
                return 0.0;
            const double position = fraction * static_cast<double>(sorted.size() - 1);
            const size_t lower = static_cast<size_t>(std::floor(position));
            const size_t upper = std::min(sorted.size() - 1, lower + 1);
            const double weight = position - static_cast<double>(lower);
            return sorted[lower] * (1.0 - weight) + sorted[upper] * weight;
        }

        size_t SlowFrameCount(size_t frames, double fraction) {
            return std::max<size_t>(1, static_cast<size_t>(std::ceil(frames * fraction)));
        }

        // The legacy low FPS fields average individual rates. The slowest-frame fields
        // report the rate over the same tail's combined duration.
        double MeanFrameRate(const std::vector<double>& sortedMs, double fraction) {
            if (sortedMs.empty())
                return 0.0;
            const size_t count = SlowFrameCount(sortedMs.size(), fraction);
            double sum = 0;
            for (size_t i = sortedMs.size() - count; i < sortedMs.size(); ++i)
                sum += sortedMs[i] > 0 ? 1000.0 / sortedMs[i] : 0.0;
            return sum / static_cast<double>(count);
        }

        double RateOverSlowFrames(const std::vector<double>& sortedMs, double fraction) {
            const size_t count = SlowFrameCount(sortedMs.size(), fraction);
            const double totalMs = std::accumulate(sortedMs.end() - count, sortedMs.end(), 0.0);
            return totalMs > 0 ? 1000.0 * count / totalMs : 0.0;
        }

        std::string FormatNumber(double value, int digits = 2) {
            char buf[64];
            std::snprintf(buf, sizeof(buf), "%.*f", digits, std::isfinite(value) ? value : 0.0);
            return buf;
        }
    }

    Stats Compute(std::vector<double> frameMs, size_t generatedFrames, std::vector<double> shownIntervals) {
        const auto invalidInterval = [](double milliseconds) {
            return !(milliseconds > 0.0) || !std::isfinite(milliseconds);
        };
        Stats stats;
        std::erase_if(frameMs, invalidInterval);
        stats.frames = frameMs.size();
        if (frameMs.empty())
            return stats;
        const double totalMs = std::accumulate(frameMs.begin(), frameMs.end(), 0.0);
        stats.seconds = totalMs / 1000.0;
        stats.averageFps = totalMs > 0 ? 1000.0 * static_cast<double>(frameMs.size()) / totalMs : 0.0;
        auto& sorted = frameMs;
        std::ranges::sort(sorted);
        stats.bestMs = sorted.front();
        stats.worstMs = sorted.back();
        stats.medianMs = Percentile(sorted, 0.5);
        stats.p95Ms = Percentile(sorted, 0.95);
        stats.p99Ms = Percentile(sorted, 0.99);
        stats.low1Fps = MeanFrameRate(sorted, 0.01);
        stats.low01Fps = MeanFrameRate(sorted, 0.001);
        stats.slowest1Fps = RateOverSlowFrames(sorted, 0.01);
        stats.slowest01Fps = RateOverSlowFrames(sorted, 0.001);
        for (double ms : frameMs)
            if (ms > 2.0 * stats.medianMs && ms > 33.3)
                stats.hitches++;
        stats.generatedFrames = generatedFrames;
        std::erase_if(shownIntervals, invalidInterval);
        if (!shownIntervals.empty()) {
            std::sort(shownIntervals.begin(), shownIntervals.end());
            stats.shownIntervalMedianMs = Percentile(shownIntervals, 0.5);
            stats.shownIntervalP95Ms = Percentile(shownIntervals, 0.95);
        }
        stats.shownFps =
            totalMs > 0 ? 1000.0 * static_cast<double>(frameMs.size() + generatedFrames) / totalMs : 0.0;
        return stats;
    }

    Pose PathAt(double elapsedSeconds) {
        constexpr double radius = 96.0, speed = 8.0;
        const double angle = elapsedSeconds * speed / radius;
        Pose pose;
        pose.x = radius * std::sin(angle);
        pose.z = radius - radius * std::cos(angle);
        pose.y = 24.0 + 12.0 * std::sin(elapsedSeconds * 0.21);

        const double dx = std::cos(angle), dz = std::sin(angle);
        pose.yaw = static_cast<float>(std::atan2(dz, dx) * 180.0 / std::numbers::pi +
                                      25.0 * std::sin(elapsedSeconds * 0.37));
        pose.pitch = static_cast<float>(-12.0 - 10.0 * std::sin(elapsedSeconds * 0.29));
        return pose;
    }

    Pose ScenePose(Scene id, double elapsedSeconds) {
        const auto turn = [](double degrees) {
            return static_cast<float>(std::remainder(degrees, 360.0));
        };
        switch (id) {
        case Scene::Horizon:
            return {0, 84, 0, 0, -18};
        case Scene::Flight:
            return {256 * std::sin(elapsedSeconds * .125), 70 + 32 * std::sin(elapsedSeconds * .25),
                    256 * (1 - std::cos(elapsedSeconds * .125)),
                    turn(elapsedSeconds * .125 * 180 / std::numbers::pi), -22};
        case Scene::Stream:
            return {64 * elapsedSeconds, 64, 64 * std::sin(elapsedSeconds * .3),
                    turn(16 * std::cos(elapsedSeconds * .3)), -18};
        case Scene::Spin:
            return {0, 56, 0, turn(180 * elapsedSeconds),
                    static_cast<float>(-22 + 18 * std::sin(elapsedSeconds))};
        case Scene::Warp: {
            // Revisit old centers as well as requesting new columns.
            constexpr int offsets[][2] = {{0, 0}, {512, 0}, {512, 512}, {-512, 512}, {0, 0}, {-512, -512}};
            constexpr int secondsPerWarp = 4;
            constexpr int waypointCount = static_cast<int>(std::size(offsets));
            const auto& offset = offsets[static_cast<int>(elapsedSeconds / secondsPerWarp) % waypointCount];
            return {double(offset[0]), 96, double(offset[1]), turn(elapsedSeconds * 30), -32};
        }
        case Scene::Dive:
            return {24 * std::sin(elapsedSeconds * .6), 18 + 68 * std::cos(elapsedSeconds * .6),
                    24 * std::cos(elapsedSeconds * .6), turn(-elapsedSeconds * .6 * 180 / std::numbers::pi),
                    static_cast<float>(-52 * std::sin(elapsedSeconds * .6))};
        case Scene::Storm:
            return {24 * elapsedSeconds, 27, 32 * std::sin(elapsedSeconds * .4),
                    turn(25 * std::cos(elapsedSeconds * .4)), -13};
        case Scene::Combined:
            return {28 * elapsedSeconds, 51, 24 * std::sin(elapsedSeconds * .25),
                    turn(12 * std::cos(elapsedSeconds * .25)), -18};
        case Scene::Swarm:
            return {0, 48, 0, turn(65 * elapsedSeconds), -12};
        case Scene::None:
            return PathAt(elapsedSeconds);
        default:
            return {0, 48, 0, 0, -18};
        }
    }

    void Run::Spawned(double x, double y, double z) {
        if (spawned)
            return;
        spawned = true;
        sx = x;
        sy = y;
        sz = z;
        phase = Phase::Warmup;
        elapsed = 0;
    }

    void Run::Shown(std::span<const double> intervalsMs) {
        if (phase == Phase::Recording)
            shownIntervals.insert(shownIntervals.end(), intervalsMs.begin(), intervalsMs.end());
    }

    Pose Run::Frame(double frameSeconds, int generatedNow, bool submitted) {
        Pose pose;
        if (!spawned || phase == Phase::Done)
            return pose;
        if (std::isfinite(frameSeconds) && frameSeconds > 0.0) {
            elapsed += frameSeconds;
            // An interval crossing the warmup boundary belongs to warmup. Begin
            // recording at the next full frame and measure a full recorded span.
            if (phase == Phase::Warmup) {
                if (elapsed >= settings.warmupSeconds)
                    phase = Phase::Recording;
            } else if (phase == Phase::Recording) {
                pendingFrameMs += frameSeconds * 1000.0;
                if (submitted) {
                    frameMs.push_back(pendingFrameMs);
                    pendingFrameMs = 0.0;
                }
                recorded += frameSeconds;
                generated += static_cast<size_t>(std::max(0, generatedNow));
                if (recorded >= settings.seconds) {
                    if (!frameMs.empty())
                        frameMs.back() += pendingFrameMs;
                    phase = Phase::Done;
                }
            }
        }
        pose = ScenePose(settings.scene, settings.moving ? elapsed : 0.0);
        if (!settings.moving && settings.scene == Scene::None)
            pose.pitch =
                -45.0f; // held: look down over the ground ahead, where play and any summoned mobs are
        pose.x += sx;
        pose.y += sy;
        pose.z += sz;
        return pose;
    }

    float Run::Progress() const {
        if (phase == Phase::Idle || phase == Phase::Joining)
            return 0.0f;
        const double total = settings.warmupSeconds + settings.seconds;
        const double progress = phase == Phase::Warmup ? elapsed : settings.warmupSeconds + recorded;
        return total > 0 ? static_cast<float>(std::clamp(progress / total, 0.0, 1.0)) : 1.0f;
    }

    std::string Summary(const Stats& s) {
        char buf[256];
        std::snprintf(buf, sizeof(buf),
                      "%.0f fps average, %.0f fps 1%% low, %.0f fps 0.1%% low (%zu frames, %zu hitches)",
                      s.averageFps, s.low1Fps, s.low01Fps, s.frames, s.hitches);
        std::string out = buf;
        if (s.generatedFrames > 0) {
            std::snprintf(buf, sizeof(buf), "; %.0f fps shown with %zu generated frames", s.shownFps,
                          s.generatedFrames);
            out += buf;
        }
        return out;
    }

    void Telemetry::Observe(int width, int height, float scale, int effective, int granted, size_t meshed,
                            size_t pending, bool focused, bool shaderReady) {
        if (!samples) {
            firstWidth = width;
            firstHeight = height;
            minScale = maxScale = scale;
            minEffectiveDistance = effective;
            minGrantedDistance = granted;
            meshedAtStart = meshed;
        }
        ++samples;
        unfocusedFrames += !focused;
        resolutionChanges += width != firstWidth || height != firstHeight;
        shaderNotReadyFrames += !shaderReady;
        minScale = std::min(minScale, scale);
        maxScale = std::max(maxScale, scale);
        minEffectiveDistance = std::min(minEffectiveDistance, effective);
        minGrantedDistance = std::min(minGrantedDistance, granted);
        meshedAtEnd = meshed;
        peakPending = std::max(peakPending, pending);
    }

    namespace {
        void AppendConfiguration(std::string& output, const Report& report) {
            output += "  \"version\": 3,\n";
            output += "  \"build\": \"" + json::Escape(report.build) + "\",\n";
            output += "  \"platform\": \"" + json::Escape(report.platform) + "\",\n";
            output += "  \"renderer\": \"" + json::Escape(report.renderer) + "\",\n";
            output += "  \"gpu\": \"" + json::Escape(report.gpu) + "\",\n";
            output += "  \"shader_pack\": \"" + json::Escape(report.shaderPack) + "\",\n";
            output += "  \"resolution\": [" + std::to_string(report.width) + ", " +
                      std::to_string(report.height) + "],\n";
            output += "  \"render_scale\": " + FormatNumber(report.renderScale) + ",\n";
            output += "  \"render_distance\": " + std::to_string(report.renderDistance) + ",\n";
            output += "  \"vsync\": " + std::string(report.vsync ? "true" : "false") + ",\n";
            output += "  \"max_fps\": " + std::to_string(report.maxFps) + ",\n";
            output += "  \"frame_generation\": " + std::to_string(report.frameGen) + ",\n";
            output += "  \"seed\": " + std::to_string(report.settings.seed) + ",\n";
        }

        void AppendScenario(std::string& output, const Report& report) {
            if (report.settings.scene != Scene::None) {
                const auto& telemetry = report.telemetry;
                output += "  \"path\": \"" + std::string(SceneName(report.settings.scene)) + "\",\n";
                output +=
                    "  \"scene\": {\"requested_distance\": " +
                    std::to_string(report.settings.requestedDistance) +
                    ", \"actors\": " + std::to_string(report.settings.sceneActors) +
                    ", \"peak_considered\": " + std::to_string(telemetry.scenePeakConsidered) +
                    ", \"peak_drawn\": " + std::to_string(telemetry.scenePeakDrawn) + ", \"mean_drawn\": " +
                    FormatNumber(telemetry.samples ? double(telemetry.sceneDrawn) / telemetry.samples : 0.0) +
                    ", \"empty_frames\": " + std::to_string(telemetry.sceneEmptyFrames) + "},\n";
            } else
                output +=
                    "  \"path\": \"" + std::string(report.settings.moving ? "flight" : "still") + "\",\n";
            output += "  \"warmup_seconds\": " + FormatNumber(report.settings.warmupSeconds) + ",\n";
        }

        void AppendStatistics(std::string& output, const Stats& stats) {
            output += "  \"frames\": " + std::to_string(stats.frames) + ",\n";
            output += "  \"seconds\": " + FormatNumber(stats.seconds, 3) + ",\n";
            output += "  \"average_fps\": " + FormatNumber(stats.averageFps) + ",\n";
            output += "  \"low_1_percent_fps\": " + FormatNumber(stats.low1Fps) + ",\n";
            output += "  \"low_0_1_percent_fps\": " + FormatNumber(stats.low01Fps) + ",\n";
            output += "  \"generated_frames\": " + std::to_string(stats.generatedFrames) + ",\n";
            output += "  \"shown_fps\": " + FormatNumber(stats.shownFps) + ",\n";
            output += "  \"shown_interval_median_ms\": " + FormatNumber(stats.shownIntervalMedianMs) + ",\n";
            output += "  \"shown_interval_p95_ms\": " + FormatNumber(stats.shownIntervalP95Ms) + ",\n";
            output += "  \"frame_ms\": {\"best\": " + FormatNumber(stats.bestMs, 3) +
                      ", \"median\": " + FormatNumber(stats.medianMs, 3) +
                      ", \"p95\": " + FormatNumber(stats.p95Ms, 3) +
                      ", \"p99\": " + FormatNumber(stats.p99Ms, 3) +
                      ", \"worst\": " + FormatNumber(stats.worstMs, 3) + "},\n";
            output += "  \"hitches\": " + std::to_string(stats.hitches) + ",\n";
            output += "  \"slowest_1_percent_fps\": " + FormatNumber(stats.slowest1Fps) + ",\n";
            output += "  \"slowest_0_1_percent_fps\": " + FormatNumber(stats.slowest01Fps) + ",\n";
        }

        void AppendTelemetry(std::string& output, const Telemetry& telemetry) {
            const auto average = [&](double total) {
                return FormatNumber(telemetry.samples ? total / telemetry.samples : 0, 4);
            };
            output +=
                "  \"telemetry\": {\"samples\": " + std::to_string(telemetry.samples) +
                ", \"frame_workers\": " + std::to_string(telemetry.frameWorkers) +
                ", \"mean_begin_acquire_ms\": " + average(telemetry.beginAcquireMs) +
                ", \"mean_selection_ms\": " + average(telemetry.selectionMs) +
                ", \"mean_entity_ms\": " + average(telemetry.entityMs) +
                ", \"mean_submit_ms\": " + average(telemetry.submitMs) +
                ", \"mean_present_ms\": " + average(telemetry.presentMs) +
                ", \"mean_pacing_ms\": " + average(telemetry.pacingMs) +
                ", \"gpu_samples\": " + std::to_string(telemetry.gpuSamples) + ", \"mean_gpu_ms\": " +
                (telemetry.gpuSamples ? FormatNumber(telemetry.gpuMs / telemetry.gpuSamples, 4) : "null") +
                ", \"unfocused_frames\": " + std::to_string(telemetry.unfocusedFrames) +
                ", \"resolution_changes\": " + std::to_string(telemetry.resolutionChanges) +
                ", \"shader_not_ready_frames\": " + std::to_string(telemetry.shaderNotReadyFrames) +
                ", \"min_effective_distance\": " + std::to_string(telemetry.minEffectiveDistance) +
                ", \"min_granted_distance\": " + std::to_string(telemetry.minGrantedDistance) +
                ", \"min_scale\": " + FormatNumber(telemetry.minScale, 4) +
                ", \"max_scale\": " + FormatNumber(telemetry.maxScale, 4) +
                ", \"meshed_at_start\": " + std::to_string(telemetry.meshedAtStart) +
                ", \"meshed_at_end\": " + std::to_string(telemetry.meshedAtEnd) +
                ", \"peak_pending\": " + std::to_string(telemetry.peakPending) +
                ", \"gpu_cull_frames\": " + std::to_string(telemetry.gpuCullFrames) +
                ", \"occlusion_frames\": " + std::to_string(telemetry.occlusionFrames) +
                ", \"reused_cull_frames\": " + std::to_string(telemetry.reusedCullFrames) +
                ", \"async_cull_frames\": " + std::to_string(telemetry.asyncCullFrames) +
                ", \"safe_mode_frames\": " + std::to_string(telemetry.safeModeFrames) +
                ", \"local_index_frames\": " + std::to_string(telemetry.localIndexFrames) +
                ", \"late_sky_frames\": " + std::to_string(telemetry.lateSkyFrames) +
                ", \"bloom_masked_frames\": " + std::to_string(telemetry.bloomMaskedFrames) +
                ", \"hiz_dispatches\": " + std::to_string(telemetry.hizDispatches) +
                ", \"near_first_frames\": " + std::to_string(telemetry.nearFirstFrames) +
                ", \"terrain_vertex_bytes\": " + std::to_string(telemetry.terrainVertexBytes) +
                ", \"terrain_index_bytes\": " + std::to_string(telemetry.terrainIndexBytes) +
                ", \"packed_vertex_bytes\": " + std::to_string(telemetry.packedVertexBytes) + "},\n";
        }

        void AppendFrameTimes(std::string& output, const std::vector<double>& frameTimesMs) {
            output += "  \"frame_times_ms\": [";
            for (size_t i = 0; i < frameTimesMs.size(); ++i) {
                if (i)
                    output += ",";
                output += FormatNumber(frameTimesMs[i], 4);
            }
            output += "]\n";
        }
    }

    std::string ToJson(const Report& report) {
        std::string output = "{\n";
        AppendConfiguration(output, report);
        AppendScenario(output, report);
        AppendStatistics(output, report.stats);
        AppendTelemetry(output, report.telemetry);
        AppendFrameTimes(output, report.frameTimesMs);
        output += "}\n";
        return output;
    }
}
