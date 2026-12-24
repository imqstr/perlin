#include "client/application/ClientApplication.hpp"
#include "client/platform/crash/CrashHandler.hpp"
#include "client/systems/diagnostics/FrameProfiler.hpp"
#include "client/systems/renderer/FrameContext.hpp"
#include "client/systems/renderer/FrameLoop.hpp"
#include "util/GamePerformance.hpp"
#include "util/Log.hpp"
#include "util/PerformancePolicy.hpp"
#include "util/SystemInfo.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <vector>

namespace perlin {
    void ClientApplication::recordPerfLine(const FrameContext& f, bool submitted) {
        struct Window {
            std::vector<float> frameMs; // reused: no allocation once warm
            std::chrono::steady_clock::time_point start{}, last{};
            double cpuStart = 0, gpuSum = 0;
            uint32_t gpuFrames = 0;
        };
        static Window w;
        const auto now = std::chrono::steady_clock::now();
        const int uptime = static_cast<int>(std::chrono::duration<double>(now - loop->startedAt).count());
        auto& profiler = frame::Profiler::Get();
        if (const auto slow = profiler.TakeSlowFrame())
            Log("perf", "slow frame at {} s: {}", uptime, *slow);
        if (w.last.time_since_epoch().count() == 0) {
            w.start = w.last = now;
            w.cpuStart = performance::CurrentThreadCpuMilliseconds();
            w.frameMs.reserve(4096);
            return;
        }
        w.frameMs.push_back(
            static_cast<float>(std::chrono::duration<double, std::milli>(now - w.last).count()));
        w.last = now;
        if (submitted) {
            if (const double gpu = renderer->LastGpuMs(); gpu >= 0.0) {
                w.gpuSum += gpu;
                ++w.gpuFrames;
            }
        }
        const double seconds = std::chrono::duration<double>(now - w.start).count();
        // Often while the game starts and joins, then rarely enough for a session of many hours.
        const double window = uptime < 300 ? 10.0 : 30.0;
        if (seconds < window || w.frameMs.size() < 2)
            return;
        const double cpuNow = performance::CurrentThreadCpuMilliseconds();
        const auto frames = static_cast<double>(w.frameMs.size());
        double total = 0;
        for (float v : w.frameMs)
            total += v;
        // 1% low: the frame rate of the slowest 1% of frames.
        const size_t worst = std::max<size_t>(1, w.frameMs.size() / 100);
        std::nth_element(w.frameMs.begin(), w.frameMs.end() - static_cast<std::ptrdiff_t>(worst),
                         w.frameMs.end());
        double slowest = 0;
        for (auto it = w.frameMs.end() - static_cast<std::ptrdiff_t>(worst); it != w.frameMs.end(); ++it)
            slowest += *it;
        slowest /= static_cast<double>(worst);
        const double frameMs = total / frames;
        const double cpuMs = (cpuNow - w.cpuStart) / frames;
        const double sampledGpuMs = renderer->TakeLogGpuMs();
        // The other times may be left over from a measurement that ended long ago.
        const double gpuMs = sampledGpuMs >= 0 ? sampledGpuMs : w.gpuFrames ? w.gpuSum / w.gpuFrames : -1.0;
        const bool limited = options.vsync || options.EffectiveFpsCap() > 0;
        const char* bound = limited && frameMs > std::max(cpuMs, gpuMs) * 1.3 ? "fps limit"
                            : gpuMs < 0                                       ? "unknown"
                            : gpuMs >= cpuMs * 0.9                            ? "gpu"
                                                                              : "cpu";
        // Log checks its format string at compile time: numbers are rounded here, not with {:.1f}.
        char line[256];
        std::snprintf(
            line, sizeof line,
            "fps %.1f frame %.2f ms cpu %.2f ms gpu %.2f ms bound %s low1%% %.1f res %dx%d scale %.0f%%",
            frames / seconds, frameMs, cpuMs, gpuMs, bound, slowest > 0 ? 1000.0 / slowest : 0.0, f.width,
            f.height, static_cast<double>(f.params.renderScale) * 100.0);
        Log("perf", "{} renderer {}; at {} s; {}; chunks {}, entities {}, memory {} MB", line,
            renderer->RendererName(), uptime, profiler.Summary().Take(), levelRenderer->MeshedChunks(),
            loop->frameEntities.size(), sysinfo::ProcessMemory() >> 20);
#if defined(__ANDROID__)
        platform::ForgetSurvivedCrash();
#endif
        w.frameMs.clear();
        w.gpuSum = 0;
        w.gpuFrames = 0;
        w.start = now;
        w.cpuStart = cpuNow;
    }

    void ClientApplication::recordFrameStats(bool submitted) {
        static const double every = diagnostics::Profile().statsSeconds;
        if (every <= 0.0)
            return;
        struct Stats {
            std::vector<double> frameMs;
            std::chrono::steady_clock::time_point last{}, windowStart{};
            double cpuStart = 0;
            uint64_t rendered = 0, parallelPasses = 0, parallelCommands = 0;
        };
        static Stats st;
        if (submitted && st.last.time_since_epoch().count() != 0) {
            ++st.rendered;
            const auto work = renderer->LastGpuWork();
            st.parallelPasses += work.parallelDrawPasses;
            st.parallelCommands += work.parallelDrawCommands;
        }
        const auto threadCpuMs = performance::CurrentThreadCpuMilliseconds;
        const auto now = std::chrono::steady_clock::now();
        if (st.last.time_since_epoch().count() != 0)
            st.frameMs.push_back(std::chrono::duration<double, std::milli>(now - st.last).count());
        else {
            st.windowStart = now;
            st.cpuStart = threadCpuMs();
        }
        st.last = now;
        const double window = std::chrono::duration<double>(now - st.windowStart).count();
        if (window < every || st.frameMs.size() < 2)
            return;
        auto& sorted = st.frameMs;
        std::sort(sorted.begin(), sorted.end());
        const auto pct = [&](double q) {
            return sorted[std::min(sorted.size() - 1,
                                   static_cast<size_t>(q * static_cast<double>(sorted.size())))];
        };
        double sum = 0;
        for (double v : sorted)
            sum += v;
        const double cpuNow = threadCpuMs();
        char line[320];
        std::snprintf(line, sizeof(line),
                      "%zu iterations in %.1f s: %.2f loops/s, %.2f submitted frames/s, "
                      "loop ms avg %.2f p50 %.2f p95 %.2f p99 %.2f max %.2f, render thread cpu %.2f ms/loop",
                      sorted.size(), window, static_cast<double>(sorted.size()) / window,
                      static_cast<double>(st.rendered) / window, sum / static_cast<double>(sorted.size()),
                      pct(0.5), pct(0.95), pct(0.99), sorted.back(),
                      (cpuNow - st.cpuStart) / static_cast<double>(sorted.size()));
        Log("framestats", "{} | vsync={} max_fps={} background_fps={} frame_gen={} away={}", line,
            options.vsync, options.maxFps, options.backgroundFps, options.frameGen, loop->frameStatsAway);
        Log("framestats", "dx12_parallel_passes={} recorded_commands={}", st.parallelPasses,
            st.parallelCommands);
        st.rendered = st.parallelPasses = st.parallelCommands = 0;
        st.frameMs.clear();
        st.windowStart = now;
        st.cpuStart = cpuNow;
    }
}
