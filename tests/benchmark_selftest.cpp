#include "client/systems/diagnostics/Benchmark.hpp"

#include <gmock/gmock.h>
#include <gtest/gtest.h>
#include <cmath>
#include <string>
#include <vector>

using namespace perlin::bench;

namespace {

    TEST(Benchmark, FrameRates) {
        std::vector<double> ms(990, 10.0);
        ms.insert(ms.end(), 10, 40.0);
        const Stats s = Compute(ms);
        EXPECT_EQ(s.frames, 1000) << "frame count";
        EXPECT_NEAR(s.averageFps, 1000.0 * 1000.0 / (990 * 10.0 + 400.0), 1e-6);
        EXPECT_NEAR(s.low1Fps, 25.0, 1e-6);
        EXPECT_NEAR(s.low01Fps, 25.0, 1e-6) << "0.1% low";
        EXPECT_NEAR(s.medianMs, 10.0, 1e-6);
        EXPECT_NEAR(s.worstMs, 40.0, 1e-6);
        EXPECT_NEAR(s.bestMs, 10.0, 1e-6);
        EXPECT_EQ(s.hitches, 10);
        EXPECT_EQ(Compute({}).frames, 0);
    }

    Settings ShortRunSettings() {
        Settings settings;
        settings.seconds = 2.0;
        settings.warmupSeconds = 1.0;
        return settings;
    }

    TEST(Benchmark, CameraPath) {
        perlin::bench::Run run(ShortRunSettings());
        EXPECT_EQ(run.Current(), Phase::Joining) << "starts joining";
        run.Frame(0.016);
        EXPECT_TRUE(run.FrameTimes().empty()) << "nothing before spawn";
        run.Spawned(100, 64, -20);
        int frames = 0;
        while (run.Current() != Phase::Done && frames < 10000) {
            const Pose p = run.Frame(0.01);
            EXPECT_TRUE(std::isfinite(p.x)) << "pose finite";
            EXPECT_TRUE(std::isfinite(p.y));
            EXPECT_TRUE(std::isfinite(p.yaw));
            frames++;
        }
        EXPECT_EQ(run.Current(), Phase::Done);
        EXPECT_GE(run.FrameTimes().size(), 198) << "records two seconds";
        EXPECT_LE(run.FrameTimes().size(), 202);

        const Pose a = PathAt(0.0), b = PathAt(0.01);
        EXPECT_NEAR(a.x, 0.0, 1e-6) << "path start";
        EXPECT_NEAR(a.z, 0.0, 1e-6);
        EXPECT_GT(a.y, 10.0);
        EXPECT_NEAR(a.x, b.x, 0.2) << "path continuous";
        EXPECT_NEAR(a.z, b.z, 0.2);
        EXPECT_LT(a.pitch, 0.0f) << "looks down";
    }

    TEST(Benchmark, GeneratedFrames) {
        // frame generation: generated frames count toward what was shown, never toward real frames
        const Stats g = Compute(std::vector<double>(100, 20.0), 100);
        EXPECT_EQ(g.frames, 100) << "real fps unchanged by generated frames";
        EXPECT_NEAR(g.averageFps, 50.0, 1e-6);
        EXPECT_EQ(g.generatedFrames, 100) << "shown fps includes generated frames";
        EXPECT_NEAR(g.shownFps, 100.0, 1e-6);
        EXPECT_THAT(Summary(g), testing::HasSubstr("100 fps shown")) << "summary names shown fps";
        EXPECT_THAT(Summary(Compute(std::vector<double>(10, 20.0))),
                    testing::Not(testing::HasSubstr("shown")))
            << "summary quiet without frame generation";
        perlin::bench::Run fg(ShortRunSettings());
        fg.Frame(0.01, 3);
        fg.Spawned(0, 64, 0);
        while (fg.Current() != Phase::Done)
            fg.Frame(0.01, 1);
        EXPECT_EQ(fg.GeneratedFrames(), fg.FrameTimes().size())
            << "generated frames counted only while recording";
    }

    TEST(Benchmark, SkippedSubmissions) {
        Settings skipped;
        skipped.warmupSeconds = 0.0;
        skipped.seconds = 0.5;
        perlin::bench::Run run(skipped);
        run.Spawned(0, 64, 0);
        run.Frame(0.125);
        run.Frame(0.125, 0, false);
        run.Frame(0.125, 0, true);
        ASSERT_EQ(run.FrameTimes().size(), 1)
            << "a skipped submission contributes time without producing a frame";
        EXPECT_NEAR(run.FrameTimes().front(), 250.0, 1e-6);
        run.Frame(0.25, 0, false);
        const Stats stats = Compute(run.FrameTimes());
        EXPECT_EQ(run.Current(), Phase::Done)
            << "a trailing submission stall is included in the benchmark duration";
        EXPECT_EQ(stats.frames, 1);
        EXPECT_NEAR(stats.averageFps, 2.0, 1e-6);
    }

    TEST(Benchmark, WarmupBoundary) {
        Settings boundary;
        boundary.warmupSeconds = 1.0;
        boundary.seconds = 1.0;
        perlin::bench::Run r(boundary);
        r.Spawned(0, 64, 0);
        r.Frame(0.8);
        r.Frame(0.7);
        EXPECT_EQ(r.Current(), Phase::Recording) << "warmup-crossing frame excluded";
        EXPECT_TRUE(r.FrameTimes().empty());
        r.Frame(0.6);
        EXPECT_EQ(r.Current(), Phase::Recording) << "full recording duration after warmup overshoot";
        r.Frame(0.4);
        EXPECT_EQ(r.Current(), Phase::Done) << "exact measured span";
        EXPECT_NEAR(Compute(r.FrameTimes()).seconds, 1.0, 1e-6);
    }

    TEST(Benchmark, Telemetry) {
        Telemetry t;
        t.Observe(1280, 720, 1, 8, 8, 50, 4, true, true);
        t.Observe(1024, 720, .8f, 6, 6, 60, 5, false, false);
        EXPECT_EQ(t.samples, 2) << "telemetry detects invalid comparison conditions";
        EXPECT_EQ(t.unfocusedFrames, 1);
        EXPECT_EQ(t.resolutionChanges, 1);
        EXPECT_EQ(t.shaderNotReadyFrames, 1);
        EXPECT_EQ(t.minEffectiveDistance, 6);
        EXPECT_EQ(t.minGrantedDistance, 6);
        EXPECT_EQ(t.meshedAtStart, 50);
        EXPECT_EQ(t.meshedAtEnd, 60);
        EXPECT_EQ(t.peakPending, 5);
    }

    TEST(Benchmark, LowFrameRateDefinitions) {
        std::vector<double> varied(198, 5);
        varied.push_back(20);
        varied.push_back(100);
        auto stats = Compute(varied);
        EXPECT_NEAR(stats.slowest1Fps, 1000.0 / 60.0, 1e-6) << "conventional and legacy low FPS definitions";
        EXPECT_NEAR(stats.low1Fps, 30, 1e-6);
    }

    TEST(Benchmark, ReportFields) {
        const std::string json = ToJson(Report{});
        EXPECT_THAT(json, testing::HasSubstr("\"frame_generation\"")) << "json frame generation fields";
        EXPECT_THAT(json, testing::HasSubstr("\"shown_fps\""));
        EXPECT_THAT(json, testing::HasSubstr("\"low_1_percent_fps\"")) << "json fields";
        EXPECT_THAT(json, testing::HasSubstr("frame_times_ms")) << "timing and telemetry fields";
        EXPECT_THAT(json, testing::HasSubstr("telemetry"));
        EXPECT_THAT(json, testing::HasSubstr("hiz_dispatches")) << "GPU workload counters";
        EXPECT_THAT(json, testing::HasSubstr("local_index_frames"));
        EXPECT_THAT(json, testing::HasSubstr("late_sky_frames"));
        EXPECT_THAT(json, testing::HasSubstr("bloom_masked_frames"));
    }
}
