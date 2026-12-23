#ifdef NDEBUG
#undef NDEBUG
#endif
#include "client/systems/replay/RenderPlan.hpp"

#include <cassert>
#include <cmath>
#include <cstdio>
#include <string>

using namespace perlin::replay;

namespace {
    RenderPlan Read(const std::string& text) {
        RenderPlan plan;
        std::string error;
        if (!ParseRenderPlan(text, plan, error)) {
            std::printf("unexpected error: %s\n", error.c_str());
            assert(false);
        }
        return plan;
    }

    std::string Error(const std::string& text) {
        RenderPlan plan;
        std::string error;
        assert(!ParseRenderPlan(text, plan, error) && !error.empty());
        return error;
    }

    std::string Shot(const std::string& settings) {
        return R"({"shots":[{"start":10,"end":20,)" + settings + "}]}";
    }

    void CheckSettingsOnly() {
        const RenderPlan plan = Read(R"({"container":"png","width":1280,"height":720,"fps":30,"comment":1})");
        assert(plan.replay.empty() && !plan.shader && !plan.renderDistance && plan.shots.empty());
        assert(plan.output.container == "png" && plan.output.width == 1280 && plan.output.fps == 30);
    }

    void CheckFullPlan() {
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
        assert(plan.replay == "clip.perlinreplay" && plan.shader == "" && plan.renderDistance == 24);
        assert(plan.output.container == "png" && plan.shots.size() == 2);

        const RenderShot& intro = plan.shots[0];
        assert(intro.name == "intro" && intro.startMs == 12000 && intro.endMs == 20000);
        assert(intro.timeline.SpeedAt(15000) == 0.5f);
        float ticks = 0;
        assert(intro.timeline.TimeOfDayAt(19000, ticks) && ticks == 6000);

        // South and down on the game's debug screen, then east and up.
        const auto& camera = intro.timeline.camera;
        assert(camera.size() == 2 && camera[0].tMs == 12000 && camera[0].interp == Interp::Hold);
        const auto looks = [](const CamKey& key, double x, double y, double z) {
            constexpr double radians = 3.14159265358979 / 180;
            const double yaw = key.yaw * radians, pitch = key.pitch * radians;
            return std::fabs(std::cos(yaw) * std::cos(pitch) - x) < 1e-3 &&
                   std::fabs(std::sin(pitch) - y) < 1e-3 &&
                   std::fabs(std::sin(yaw) * std::cos(pitch) - z) < 1e-3;
        };
        assert(looks(camera[0], 0, -0.5, 0.8660) && camera[0].fov == 70);
        assert(looks(camera[1], 0.9397, 0.3420, 0) && camera[1].fov == 50);

        const RenderShot& second = plan.shots[1];
        assert(second.name == "shot_02" && second.timeline.camera.empty() && second.timeline.speed.empty());
        assert(second.timeline.TimeOfDayAt(30500, ticks) && ticks == 6000);
    }

    void CheckErrors() {
        assert(!Error("").empty() && !Error("[]").empty());
        assert(Error(R"({"container":"mp5"})").contains("mp5"));
        assert(Error(R"({"container":4})").contains("container"));
        assert(Error(R"({"renderDistance":500})").contains("from 2 to 128"));
        assert(Error(R"({"shots":[]})").contains("list"));
        assert(Error(R"({"shots":[{"start":5,"end":5}]})").contains("end must be after start"));
        assert(Error(R"({"shots":[{"name":"a","start":5}]})").starts_with("shot 1 (a): end "));
        // Settings that would change nothing are mistakes.
        assert(Error(R"({"range":2,"shots":[{"start":5,"end":6}]})").contains("range"));
        assert(Error(R"({"renderDistence":9,"shots":[{"start":5,"end":6}]})").contains("renderDistence"));
        assert(Error(Shot(R"("tod":1)")).contains("tod"));
        assert(Error(Shot(R"("speed":0)")).contains("speed"));
        assert(Error(Shot(R"("timeOfDay":[])")).contains("timeOfDay"));

        const std::string at = R"("x":0,"y":0,"z":0,"yaw":0,"pitch":0)";
        assert(Error(Shot(R"("camera":[{"t":10}])")).contains("camera key 1: x "));
        assert(Error(Shot(R"("camera":[{"t":2,)" + at + "}]")).contains("t must be a number from 10 to 20"));
        assert(Error(Shot(R"("camera":[{"t":10,"ease":"fast",)" + at + "}]")).contains("easeInOut"));
        assert(Error(Shot(R"("camera":[{"t":11,)" + at + R"(},{"t":11.04,)" + at + "}]"))
                   .contains("camera keys at 11000 and 11040 ms"));
        assert(Read(Shot(R"("camera":[{"t":11.1,)" + at + R"(},{"t":11.15,)" + at + "}]"))
                   .shots[0]
                   .timeline.camera.size() == 2);
    }
}

int main() {
    CheckSettingsOnly();
    CheckFullPlan();
    CheckErrors();
    std::puts("render_plan_selftest ok");
}
