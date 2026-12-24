#pragma once
#include "client/systems/diagnostics/ProfileSettings.hpp"
#include "util/Env.hpp"
#include "util/Log.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <string>
#include <vector>

namespace perlin::frame {
    class Profiler {
    public:
        enum Stage {
            Logic,
            LevelUpdate,
            LevelRender,
            Entities,
            Hand,
            Hud,
            EndFrame,
            Frame,
            Particles,
            Weather,
            Input,
            Session,
            Prep,
            Tick,
            Gpu,
            FormLayout,
            FormScene,
            HudLayout,
            HudScene,
            UiGeometry,
            UiUpload,
            HudState,
            RayVolume,
            FormScroll,
            MeshDemand,
            MeshSchedule,
            MeshUpload,
            Audio,
            TileAnimation,
            FrameAcquire,
            Present,
            JavaPackRecord,
            TranslucentSort,
            UiTextureLoad,
            TerrainPage,
            TerrainIndices,
            EntityActors,
            EntityPoses,
            EntityParticles,
            EntityLabels,
            FrameUploads,
            SkinDispatch,
            CommandRecording,
            FrameSubmit,
            FrameCleanup,
            PostSetup,
            DeviceBegin,
            SurfaceAcquire,
            kStages
        };

        static Profiler& Get() {
            static Profiler profiler;
            return profiler;
        }
        bool Enabled() const {
            return enabled;
        }
        void Add(Stage stage, double ms) {
            total[stage] += ms;
            last[stage] += ms;
        }

        void AddToAverage(Stage stage, double ms) {
            total[stage] += ms;
        }

        bool FinishFrame(std::chrono::steady_clock::time_point frameStart) {
            if (!enabled)
                return false;
            const double frameMs =
                std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - frameStart)
                    .count();
            total[Frame] += frameMs;
            last[Frame] = frameMs;
            if (typicalMs > 0.0 && frameMs > typicalMs * 2.0 && frameMs > typicalMs + kHitchMarginMs)
                LogHitch(frameMs);
            typicalMs =
                typicalMs <= 0.0 ? frameMs : typicalMs * 0.95 + std::min(frameMs, typicalMs * 3.0) * 0.05;
            for (int i = 0; i < kStages; i++) {
                worst[i] = std::max(worst[i], last[i]);
                last[i] = 0;
            }
            frameTimes.push_back(frameMs);
            ++frames;
            // The report window includes time spent logging hitches, unlike the frame sample.
            const auto now = std::chrono::steady_clock::now();
            if (frames == 1)
                reportStart = frameStart;
            if (frames < kReportFrameCount && now - reportStart < kReportInterval)
                return false;
            Report();
            return true;
        }

    private:
        static constexpr double kHitchMarginMs = 6.0;
        static constexpr int kReportFrameCount = 240;
        static constexpr auto kReportInterval = std::chrono::seconds(5);

        void LogHitch(double frameMs) const {
            std::string line = "hitch " + std::to_string(static_cast<int>(frameMs)) + " ms (typical " +
                               std::to_string(static_cast<int>(typicalMs)) + "):";
            char buf[64];
            for (int i = 0; i < kStages; i++)
                if (i != Frame && last[i] >= 1.0) {
                    std::snprintf(buf, sizeof(buf), " %s=%.1f", kNames[i], last[i]);
                    line += buf;
                }
            Log("profile", "{}", line);
        }

        void Report() {
            std::ranges::sort(frameTimes);
            const size_t sampleCount = frameTimes.size();
            const auto percentile = [&](size_t percent) {
                return frameTimes[(sampleCount * percent - 1) / 100];
            };
            const double p99 = percentile(99);
            char buf[96];
            std::string line = "avg ms:";
            for (int i = 0; i < kStages; i++) {
                std::snprintf(buf, sizeof(buf), " %s=%.2f", kNames[i], total[i] / frames);
                line += buf;
            }
            line += " | worst ms:";
            for (int i = 0; i < kStages; i++) {
                std::snprintf(buf, sizeof(buf), " %s=%.2f", kNames[i], worst[i]);
                line += buf;
            }
            std::snprintf(buf, sizeof(buf), " | avg %.1f fps, 1%% low %.1f fps",
                          total[Frame] > 0 ? 1000.0 * frames / total[Frame] : 0.0,
                          p99 > 0 ? 1000.0 / p99 : 0.0);
            line += buf;
            std::snprintf(buf, sizeof(buf), " | frame ms p50=%.2f p95=%.2f p99=%.2f", percentile(50),
                          percentile(95), p99);
            line += buf;
            Log("profile", "{}", line);
            std::ranges::fill(total, 0.0);
            std::ranges::fill(worst, 0.0);
            frameTimes.clear();
            frames = 0;
        }

        static constexpr const char* kNames[kStages] = {"logic",
                                                        "level update",
                                                        "level render",
                                                        "entities",
                                                        "hand",
                                                        "hud",
                                                        "end frame",
                                                        "frame",
                                                        "particles",
                                                        "weather",
                                                        "input",
                                                        "session",
                                                        "prep",
                                                        "tick",
                                                        "gpu",
                                                        "form layout",
                                                        "form scene",
                                                        "hud layout",
                                                        "hud scene",
                                                        "ui geometry",
                                                        "ui upload",
                                                        "hud state",
                                                        "ray volume",
                                                        "form scroll",
                                                        "mesh demand",
                                                        "mesh schedule",
                                                        "mesh upload",
                                                        "audio",
                                                        "tile animation",
                                                        "frame acquire",
                                                        "present",
                                                        "java pack record",
                                                        "translucent sort",
                                                        "ui texture load",
                                                        "terrain page",
                                                        "terrain indices",
                                                        "entity actors",
                                                        "entity poses",
                                                        "entity particles",
                                                        "entity labels",
                                                        "frame uploads",
                                                        "skin dispatch",
                                                        "command recording",
                                                        "frame submit",
                                                        "frame cleanup",
                                                        "post setup",
                                                        "device begin",
                                                        "surface acquire"};
        bool enabled = diagnostics::Profile().enabled;
        double total[kStages] = {};
        double worst[kStages] = {};
        double last[kStages] = {};
        double typicalMs = 0.0; // Smoothed frame time in ms, carried across report windows.
        std::vector<double> frameTimes;
        int frames = 0;
        std::chrono::steady_clock::time_point reportStart{};
    };

    class ProfileScope {
    public:
        explicit ProfileScope(Profiler::Stage stage) : stage(stage) {
            if (Profiler::Get().Enabled())
                start = std::chrono::steady_clock::now();
        }
        ~ProfileScope() {
            if (Profiler::Get().Enabled())
                Profiler::Get().Add(
                    stage, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start)
                               .count());
        }
        ProfileScope(const ProfileScope&) = delete;
        ProfileScope& operator=(const ProfileScope&) = delete;

    private:
        Profiler::Stage stage;
        std::chrono::steady_clock::time_point start;
    };
}
