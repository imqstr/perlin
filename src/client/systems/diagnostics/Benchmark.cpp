#include "client/systems/diagnostics/Benchmark.hpp"
#include "util/JsonText.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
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

        std::string Num(double v, int digits = 2) {
            char buf[64];
            std::snprintf(buf, sizeof(buf), "%.*f", digits, std::isfinite(v) ? v : 0.0);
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

    Pose PathAt(double t) {

        constexpr double kPi = 3.14159265358979323846;
        constexpr double radius = 96.0, speed = 8.0;
        const double angle = t * speed / radius;
        Pose p;
        p.x = radius * std::sin(angle);
        p.z = radius - radius * std::cos(angle);
        p.y = 24.0 + 12.0 * std::sin(t * 0.21);

        const double dx = std::cos(angle), dz = std::sin(angle);
        p.yaw = static_cast<float>(std::atan2(dz, dx) * 180.0 / kPi + 25.0 * std::sin(t * 0.37));
        p.pitch = static_cast<float>(-12.0 - 10.0 * std::sin(t * 0.29));
        return p;
    }

    Pose ScenePose(Scene id, double t) {
        constexpr double pi = 3.141592653589793;
        const auto turn = [](double degrees) {
            return static_cast<float>(std::remainder(degrees, 360.0));
        };
        switch (id) {
        case Scene::Horizon:
            return {0, 84, 0, 0, -18};
        case Scene::Flight:
            return {256 * std::sin(t * .125), 70 + 32 * std::sin(t * .25), 256 * (1 - std::cos(t * .125)),
                    turn(t * .125 * 180 / pi), -22};
        case Scene::Stream:
            return {64 * t, 64, 64 * std::sin(t * .3), turn(16 * std::cos(t * .3)), -18};
        case Scene::Spin:
            return {0, 56, 0, turn(180 * t), static_cast<float>(-22 + 18 * std::sin(t))};
        case Scene::Warp: {
            // Revisit old centers as well as requesting new columns.
            constexpr int offsets[][2] = {{0, 0}, {512, 0}, {512, 512}, {-512, 512}, {0, 0}, {-512, -512}};
            const auto& offset = offsets[static_cast<int>(t / 4) % 6];
            return {double(offset[0]), 96, double(offset[1]), turn(t * 30), -32};
        }
        case Scene::Dive:
            return {24 * std::sin(t * .6), 18 + 68 * std::cos(t * .6), 24 * std::cos(t * .6),
                    turn(-t * .6 * 180 / pi), static_cast<float>(-52 * std::sin(t * .6))};
        case Scene::Storm:
            return {24 * t, 27, 32 * std::sin(t * .4), turn(25 * std::cos(t * .4)), -13};
        case Scene::Combined:
            return {28 * t, 51, 24 * std::sin(t * .25), turn(12 * std::cos(t * .25)), -18};
        case Scene::Swarm:
            return {0, 48, 0, turn(65 * t), -12};
        case Scene::None:
            return PathAt(t);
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

    std::string ToJson(const Report& r) {
        const Stats& s = r.stats;
        std::string j = "{\n";
        j += "  \"version\": 3,\n";
        j += "  \"build\": \"" + json::Escape(r.build) + "\",\n";
        j += "  \"platform\": \"" + json::Escape(r.platform) + "\",\n";
        j += "  \"renderer\": \"" + json::Escape(r.renderer) + "\",\n";
        j += "  \"gpu\": \"" + json::Escape(r.gpu) + "\",\n";
        j += "  \"shader_pack\": \"" + json::Escape(r.shaderPack) + "\",\n";
        j += "  \"resolution\": [" + std::to_string(r.width) + ", " + std::to_string(r.height) + "],\n";
        j += "  \"render_scale\": " + Num(r.renderScale) + ",\n";
        j += "  \"render_distance\": " + std::to_string(r.renderDistance) + ",\n";
        j += "  \"vsync\": " + std::string(r.vsync ? "true" : "false") + ",\n";
        j += "  \"max_fps\": " + std::to_string(r.maxFps) + ",\n";
        j += "  \"frame_generation\": " + std::to_string(r.frameGen) + ",\n";
        j += "  \"seed\": " + std::to_string(r.settings.seed) + ",\n";
        if (r.settings.scene != Scene::None) {
            const auto& telemetry = r.telemetry;
            j += "  \"path\": \"" + std::string(SceneName(r.settings.scene)) + "\",\n";
            j += "  \"scene\": {\"requested_distance\": " + std::to_string(r.settings.requestedDistance) +
                 ", \"actors\": " + std::to_string(r.settings.sceneActors) +
                 ", \"peak_considered\": " + std::to_string(telemetry.scenePeakConsidered) +
                 ", \"peak_drawn\": " + std::to_string(telemetry.scenePeakDrawn) + ", \"mean_drawn\": " +
                 Num(telemetry.samples ? double(telemetry.sceneDrawn) / telemetry.samples : 0.0) +
                 ", \"empty_frames\": " + std::to_string(telemetry.sceneEmptyFrames) + "},\n";
        } else
            j += "  \"path\": \"" + std::string(r.settings.moving ? "flight" : "still") + "\",\n";
        j += "  \"warmup_seconds\": " + Num(r.settings.warmupSeconds) + ",\n";
        j += "  \"frames\": " + std::to_string(s.frames) + ",\n";
        j += "  \"seconds\": " + Num(s.seconds, 3) + ",\n";
        j += "  \"average_fps\": " + Num(s.averageFps) + ",\n";
        j += "  \"low_1_percent_fps\": " + Num(s.low1Fps) + ",\n";
        j += "  \"low_0_1_percent_fps\": " + Num(s.low01Fps) + ",\n";
        j += "  \"generated_frames\": " + std::to_string(s.generatedFrames) + ",\n";
        j += "  \"shown_fps\": " + Num(s.shownFps) + ",\n";
        j += "  \"shown_interval_median_ms\": " + Num(s.shownIntervalMedianMs) + ",\n";
        j += "  \"shown_interval_p95_ms\": " + Num(s.shownIntervalP95Ms) + ",\n";
        j += "  \"frame_ms\": {\"best\": " + Num(s.bestMs, 3) + ", \"median\": " + Num(s.medianMs, 3) +
             ", \"p95\": " + Num(s.p95Ms, 3) + ", \"p99\": " + Num(s.p99Ms, 3) +
             ", \"worst\": " + Num(s.worstMs, 3) + "},\n";
        j += "  \"hitches\": " + std::to_string(s.hitches) + ",\n";
        j += "  \"slowest_1_percent_fps\": " + Num(s.slowest1Fps) + ",\n";
        j += "  \"slowest_0_1_percent_fps\": " + Num(s.slowest01Fps) + ",\n";
        const auto& t = r.telemetry;
        const auto average = [&](double total) {
            return Num(t.samples ? total / t.samples : 0, 4);
        };
        j += "  \"telemetry\": {\"samples\": " + std::to_string(t.samples) +
             ", \"frame_workers\": " + std::to_string(t.frameWorkers) +
             ", \"mean_begin_acquire_ms\": " + average(t.beginAcquireMs) +
             ", \"mean_selection_ms\": " + average(t.selectionMs) +
             ", \"mean_entity_ms\": " + average(t.entityMs) + ", \"mean_submit_ms\": " + average(t.submitMs) +
             ", \"mean_present_ms\": " + average(t.presentMs) +
             ", \"mean_pacing_ms\": " + average(t.pacingMs) +
             ", \"gpu_samples\": " + std::to_string(t.gpuSamples) +
             ", \"mean_gpu_ms\": " + (t.gpuSamples ? Num(t.gpuMs / t.gpuSamples, 4) : "null") +
             ", \"unfocused_frames\": " + std::to_string(t.unfocusedFrames) +
             ", \"resolution_changes\": " + std::to_string(t.resolutionChanges) +
             ", \"shader_not_ready_frames\": " + std::to_string(t.shaderNotReadyFrames) +
             ", \"min_effective_distance\": " + std::to_string(t.minEffectiveDistance) +
             ", \"min_granted_distance\": " + std::to_string(t.minGrantedDistance) +
             ", \"min_scale\": " + Num(t.minScale, 4) + ", \"max_scale\": " + Num(t.maxScale, 4) +
             ", \"meshed_at_start\": " + std::to_string(t.meshedAtStart) +
             ", \"meshed_at_end\": " + std::to_string(t.meshedAtEnd) +
             ", \"peak_pending\": " + std::to_string(t.peakPending) +
             ", \"gpu_cull_frames\": " + std::to_string(t.gpuCullFrames) +
             ", \"occlusion_frames\": " + std::to_string(t.occlusionFrames) +
             ", \"reused_cull_frames\": " + std::to_string(t.reusedCullFrames) +
             ", \"async_cull_frames\": " + std::to_string(t.asyncCullFrames) +
             ", \"safe_mode_frames\": " + std::to_string(t.safeModeFrames) +
             ", \"local_index_frames\": " + std::to_string(t.localIndexFrames) +
             ", \"late_sky_frames\": " + std::to_string(t.lateSkyFrames) +
             ", \"bloom_masked_frames\": " + std::to_string(t.bloomMaskedFrames) +
             ", \"hiz_dispatches\": " + std::to_string(t.hizDispatches) +
             ", \"near_first_frames\": " + std::to_string(t.nearFirstFrames) +
             ", \"terrain_vertex_bytes\": " + std::to_string(t.terrainVertexBytes) +
             ", \"terrain_index_bytes\": " + std::to_string(t.terrainIndexBytes) +
             ", \"packed_vertex_bytes\": " + std::to_string(t.packedVertexBytes) + "},\n";
        j += "  \"frame_times_ms\": [";
        for (size_t i = 0; i < r.frameTimesMs.size(); ++i) {
            if (i)
                j += ",";
            j += Num(r.frameTimesMs[i], 4);
        }
        j += "]\n";
        j += "}\n";
        return j;
    }
}
