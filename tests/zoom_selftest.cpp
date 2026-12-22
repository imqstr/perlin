#ifdef NDEBUG
#undef NDEBUG
#endif
#include "client/systems/input/Zoom.hpp"
#include <cassert>
#include <cmath>
using namespace perlin;

static void CheckCinematicRelease() {
    ZoomSettings settings;
    settings.inSeconds = settings.outSeconds = 0.0f;
    settings.level = 0.25f;
    Zoom zoom(settings);

    // With no elapsed frame time, all scaled motion stays in the smoothing pool.
    const auto held = zoom.Update(0.0f, true, 0.0f, {8.0f, -4.0f});
    assert(zoom.Active() && held.yaw == 0.0f && held.pitch == 0.0f);
    const auto released = zoom.Update(0.0f, false, 0.0f, {1.0f, 2.0f});
    assert(!zoom.Active());
    assert(std::abs(released.yaw - 3.0f) < 1e-5f);
    assert(std::abs(released.pitch - 1.0f) < 1e-5f);
    const auto next = zoom.Update(0.016f, false, 0.0f, {});
    assert(next.yaw == 0.0f && next.pitch == 0.0f);
}

int main() {
    CheckCinematicRelease();
    ZoomSettings cfg;
    Zoom zoom(cfg);
    for (float base : {70.f, 90.f, 45.f, 110.f}) {
        for (int frame = 0; frame < 60; ++frame)
            zoom.Update(0.005f, true, 0, {1, 0});
        const float ratio = std::tan(zoom.Fov(base) * 0.00872664626f) / std::tan(base * 0.00872664626f);
        assert(std::abs(ratio - cfg.level) < 1e-5f);
        for (int frame = 0; frame < 60; ++frame)
            zoom.Update(0.005f, false, 0, {});
        assert(zoom.Fov(base) == base);
    }
    cfg.resetOnPress = false;
    cfg.level = 1;
    cfg.inSeconds = cfg.outSeconds = 0;
    Zoom retained(cfg);
    retained.Update(0.01f, true, 0, {});
    assert(retained.Fov(80) < 76);
    retained.Update(0.01f, false, 0, {});
    cfg.level = 0.25f;
    retained.SetConfig(cfg);
    retained.Update(0.01f, true, 0, {});
    assert(retained.Fov(80) < 25);
    retained.Update(0.01f, true, -100, {});
    for (int i = 0; i < 60; ++i)
        retained.Update(0.01f, true, 0, {});
    assert(retained.Fov(80) < 76);
}
