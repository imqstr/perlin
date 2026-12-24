#include "client/systems/replay/RenderPlan.hpp"

#include <gtest/gtest.h>
#include <cmath>
#include <cstdio>
#include <string>

using namespace perlin::replay;

namespace {
    RenderPlan Read(const std::string& text) {
        RenderPlan plan;
        std::string error;
        EXPECT_TRUE(ParseRenderPlan(text, plan, error)) << error;
        return plan;
    }

    std::string Error(const std::string& text) {
        RenderPlan plan;
        std::string error;
        EXPECT_FALSE(ParseRenderPlan(text, plan, error));
        EXPECT_FALSE(error.empty());
        return error;
    }

    std::string Shot(const std::string& settings) {
        return R"({"shots":[{"start":10,"end":20,)" + settings + "}]}";
    }

    TEST(RenderPlan, SettingsOnly) {
        const RenderPlan plan = Read(R"({"container":"png","width":1280,"height":720,"fps":30,"comment":1})");
        EXPECT_TRUE(plan.replay.empty());
        EXPECT_FALSE(plan.shader);
        EXPECT_FALSE(plan.renderDistance);
        EXPECT_TRUE(plan.shots.empty());
        EXPECT_EQ(plan.output.container, "png");
        EXPECT_EQ(plan.output.width, 1280);
        EXPECT_EQ(plan.output.fps, 30);
    }

    TEST(RenderPlan, FullPlan) {
        const RenderPlan plan = Read(R"({
            "replay": "clip.perlinreplay", "shader": "", "renderDistance": 24, "container": "png",
            "shots": [
                {"name": "intro", "start": 12, "end": 20, "timeOfDay": 6000, "speed": 0.5,
                 "camera": [
                    {"t": 20, "x": 5, "y": 70, "z": -3, "yaw": -90, "pitch": -20, "fov": 50, "ease": "linear"},
                    {"t": 12, "x": 1, "y": 80, "z": 2, "yaw": 0, "pitch": 30, "ease": "hold"}
                 ]},
                {"start": 30, "end": 31, "timeOfDay": [{"t": 30, "value": 0}, {"t": 31, "value": 12000}]}
            ]
        })");
        EXPECT_EQ(plan.replay, "clip.perlinreplay");
        EXPECT_EQ(plan.shader, "");
        EXPECT_EQ(plan.renderDistance, 24);
        EXPECT_EQ(plan.output.container, "png");
        ASSERT_EQ(plan.shots.size(), 2);

        const RenderShot& intro = plan.shots[0];
        EXPECT_EQ(intro.name, "intro");
        EXPECT_EQ(intro.startMs, 12000);
        EXPECT_EQ(intro.endMs, 20000);
        EXPECT_EQ(intro.timeline.SpeedAt(15000), 0.5f);
        float ticks = 0;
        EXPECT_TRUE(intro.timeline.TimeOfDayAt(19000, ticks));
        EXPECT_EQ(ticks, 6000);

        // South and down on the game's debug screen, then east and up.
        const auto& camera = intro.timeline.camera;
        ASSERT_EQ(camera.size(), 2);
        EXPECT_EQ(camera[0].tMs, 12000);
        EXPECT_EQ(camera[0].interp, Interp::Hold);
        const auto looks = [](const CamKey& key, double x, double y, double z) {
            constexpr double radians = 3.14159265358979 / 180;
            const double yaw = key.yaw * radians, pitch = key.pitch * radians;
            return std::fabs(std::cos(yaw) * std::cos(pitch) - x) < 1e-3 &&
                   std::fabs(std::sin(pitch) - y) < 1e-3 &&
                   std::fabs(std::sin(yaw) * std::cos(pitch) - z) < 1e-3;
        };
        EXPECT_TRUE(looks(camera[0], 0, -0.5, 0.8660));
        EXPECT_EQ(camera[0].fov, 70);
        EXPECT_TRUE(looks(camera[1], 0.9397, 0.3420, 0));
        EXPECT_EQ(camera[1].fov, 50);

        const RenderShot& second = plan.shots[1];
        EXPECT_EQ(second.name, "shot_02");
        EXPECT_TRUE(second.timeline.camera.empty());
        EXPECT_TRUE(second.timeline.speed.empty());
        EXPECT_TRUE(second.timeline.TimeOfDayAt(30500, ticks));
        EXPECT_EQ(ticks, 6000);
    }

    TEST(RenderPlan, Errors) {
        EXPECT_FALSE(Error("").empty());
        EXPECT_FALSE(Error("[]").empty());
        EXPECT_TRUE(Error(R"({"container":"mp5"})").contains("mp5"));
        EXPECT_TRUE(Error(R"({"container":4})").contains("container"));
        EXPECT_TRUE(Error(R"({"renderDistance":500})").contains("from 2 to 128"));
        EXPECT_TRUE(Error(R"({"shots":[]})").contains("list"));
        EXPECT_TRUE(Error(R"({"shots":[{"start":5,"end":5}]})").contains("end must be after start"));
        EXPECT_TRUE(Error(R"({"shots":[{"name":"a","start":5}]})").starts_with("shot 1 (a): end "));
        // Settings that would change nothing are mistakes.
        EXPECT_TRUE(Error(R"({"range":2,"shots":[{"start":5,"end":6}]})").contains("range"));
        EXPECT_TRUE(
            Error(R"({"renderDistence":9,"shots":[{"start":5,"end":6}]})").contains("renderDistence"));
        EXPECT_TRUE(Error(Shot(R"("tod":1)")).contains("tod"));
        EXPECT_TRUE(Error(Shot(R"("speed":0)")).contains("speed"));
        EXPECT_TRUE(Error(Shot(R"("timeOfDay":[])")).contains("timeOfDay"));

        const std::string at = R"("x":0,"y":0,"z":0,"yaw":0,"pitch":0)";
        EXPECT_TRUE(Error(Shot(R"("camera":[{"t":10}])")).contains("camera key 1: x "));
        EXPECT_TRUE(
            Error(Shot(R"("camera":[{"t":2,)" + at + "}]")).contains("t must be a number from 10 to 20"));
        EXPECT_TRUE(Error(Shot(R"("camera":[{"t":10,"ease":"fast",)" + at + "}]")).contains("easeInOut"));
        EXPECT_TRUE(Error(Shot(R"("camera":[{"t":11,)" + at + R"(},{"t":11.04,)" + at + "}]"))
                        .contains("camera keys at 11000 and 11040 ms"));
        EXPECT_EQ(Read(Shot(R"("camera":[{"t":11.1,)" + at + R"(},{"t":11.15,)" + at + "}]"))
                      .shots[0]
                      .timeline.camera.size(),
                  2);
    }
}
