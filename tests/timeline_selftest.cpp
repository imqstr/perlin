#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>
#include "client/systems/replay/Timeline.hpp"
using namespace perlin::replay;
namespace {
    void CheckKeyBoundaries() {
        Timeline timeline;
        timeline.SetSpeed({0, 1});
        timeline.SetSpeed({49.99, 2});
        assert(timeline.speed.size() == 1 && timeline.speed.front().value == 2);
        timeline.SetTimeOfDay({0, 1000});
        timeline.SetTimeOfDay({50, 2000});
        assert(timeline.timeOfDay.size() == 2);
        // Equal distances select the later key, including at the tolerance boundary.
        assert(timeline.RemoveNear(kTimeOfDayTrack, 25, 25));
        assert(timeline.timeOfDay.size() == 1 && timeline.timeOfDay.front().value == 1000);
        assert(!timeline.RemoveNear(kSpeedTrack, 200, 150));

        assert(CloseKeyError("Camera", {}).empty() && CloseKeyError("Camera", {1000, 0, 50}).empty());
        const std::string error = CloseKeyError("Camera", {2000, 1040, 0, 1000});
        assert(error.starts_with("Camera keys at 1000 and 1040 ms"));
    }

    void CheckExportBoundaries() {
        Timeline timeline;
        timeline.SetSpeed({0, 2, Interp::Hold});
        timeline.SetSpeed({100, 1});
        assert(CountExportFrames(timeline, 0, 100.01, 20) == 1);
        assert(CountExportFrames(timeline, 0, 100.02, 20) == 2);
        const auto times = ExportTimes(timeline, 0, 200, 20, {200, -1, 100, 100.01, 100.02, 100});
        assert((times == std::vector<double>{0.15, 0, 0.05, 0.05, 0.10, 0.05}));
    }
}

int main() {
    CheckKeyBoundaries();
    CheckExportBoundaries();
    Timeline t;
    CamKey a;
    a.tMs = 0;
    a.x = 0;
    a.yaw = 350;
    a.fov = 70;
    a.interp = Interp::Linear;
    CamKey b;
    b.tMs = 1000;
    b.x = 10;
    b.yaw = 10;
    b.fov = 90;
    t.SetCamera(b);
    t.SetCamera(a);
    assert(t.camera.size() == 2 && t.camera[0].tMs == 0);
    CamPose p;
    assert(t.EvaluateCamera(500, p));
    assert(std::fabs(p.x - 5) < 1e-6);
    assert(std::fabs(p.yaw - 360) < 1e-3 || std::fabs(p.yaw) < 1e-3);
    assert(std::fabs(p.fov - 80) < 1e-3);
    assert(t.EvaluateCamera(-5, p) && p.x == 0 && t.EvaluateCamera(5000, p) && p.x == 10);
    t.SetSpeed({0, 1, Interp::Linear});
    t.SetSpeed({1000, 3, Interp::Linear});
    assert(std::fabs(t.SpeedAt(500) - 2) < 1e-4);
    t.SetTimeOfDay({0, 23000, Interp::Linear});
    t.SetTimeOfDay({1000, 1000, Interp::Linear});
    float tod;
    assert(t.TimeOfDayAt(500, tod) && std::fabs(tod - 0) < 1.0);
    Timeline u;
    assert(Timeline::FromJson(t.ToJson(), u));
    assert(u.camera.size() == 2 && u.speed.size() == 2 && u.timeOfDay.size() == 2);
    assert(CountExportFrames(Timeline{}, 0, 2000, 30) == 60);
    assert(t.RemoveNear(kCameraTrack, 20) && t.camera.size() == 1);
    std::puts("timeline_selftest ok");
}
