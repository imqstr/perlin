#ifdef NDEBUG
#undef NDEBUG
#endif
#include "client/systems/renderer/gpu/terrain/OcclusionTuner.hpp"
#include "client/systems/renderer/gpu/terrain/TerrainCrossover.hpp"
#include <cassert>
#include <iostream>
using namespace perlin::gpu;

int main() {
    OcclusionScene scene;
    scene.width = 1280;
    scene.height = 720;
    scene.radius = 8;
    scene.adaptive = true;
    scene.work = 1000000;
    for (bool wins : {false, true}) {
        OcclusionTuner tuner;
        unsigned samples = 0;
        for (int frame = 0; frame < 45; ++frame) {
            bool enabled = tuner.Select(scene, true, true);
            if (auto id = tuner.Sample()) {
                ++samples;
                if (id.index == 0)
                    tuner.Observe({{id.generation, 7}, 0.001}); // future sample
                tuner.Observe({id, enabled ? 6.0 : wins ? 3.0 : 6.1});
            }
        }
        assert(samples == 8);
        auto moved = scene;
        for (int frame = 0; frame < 1500; ++frame) {
            moved.camera[0] += .1f;
            moved.meshEpoch++;
            moved.work = 950000 + (frame % 100) * 1000;
            assert(tuner.Select(moved, true, true) == !wins);
            assert(!tuner.Sample() && !tuner.Busy());
            if (frame % 29 == 0)
                tuner.CancelTrial();
        }
        moved.width = 1920;
        assert(tuner.Select(moved, true, true));
        tuner.Reset();
        assert(tuner.Select(scene, true, true));
    }
    OcclusionTuner interrupted;
    for (int frame = 0; frame < 18; ++frame)
        interrupted.Select(scene, true, true);
    assert(interrupted.Busy());
    auto next = scene;
    next.camera[0] += 1;
    for (int frame = 0; frame < 100; ++frame) {
        assert(interrupted.Select(next, true, true));
        assert(!interrupted.Sample());
    }
    // Allow cooldown to end and ensure a full trial still has time to finish.
    unsigned samples = 0;
    for (int frame = 0; frame < 150; ++frame) {
        const bool enabled = interrupted.Select(next, true, true);
        if (auto sample = interrupted.Sample()) {
            ++samples;
            interrupted.Observe({sample, enabled ? 8.0 : 4.0});
        }
    }
    assert(samples == 8 && !interrupted.Select(next, true, true));
    TerrainCrossover crossover;
    TerrainTimingKey key;
    key.sections = 700;
    for (int frame = 0; frame < 60; ++frame) {
        const bool cpu = crossover.Select(key, true, false);
        if (auto sample = crossover.Sample())
            crossover.Observe({sample, 1.0, cpu ? 5.1 : 5.0});
    }
    for (int frame = 0; frame < 1500; ++frame) {
        key.camera[0] += 0.1f;
        key.meshEpoch++;
        assert(!crossover.Select(key, true, false));
        assert(!crossover.Sample());
    }
    std::cout
        << "occlusion decision reuse, stale readback rejection, interrupted trial cooldown and CPU/GPU tie cooldown passed\n";
}
