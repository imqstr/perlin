#include "client/systems/renderer/gpu/device/GpuWork.hpp"

#include <gtest/gtest.h>

using perlin::gpu::GpuWork;

TEST(GpuWork, TellsWhatTheDriverHasToDo) {
    GpuWork work;
    EXPECT_EQ(work.Describe(), "0 new pipelines, 0 new textures, 0.0 MB sent");
    work.AddPipeline("terrain_solid");
    work.AddTexture();
    work.AddUpload(3 << 20);
    work.NextFrame();
    work.AddPipeline("entity");
    work.AddUpload(1 << 19);
    EXPECT_EQ(work.Describe(), "2 new pipelines (entity, terrain_solid), 1 new textures, 3.5 MB sent");
}

TEST(GpuWork, ForgetsFinishedFrames) {
    GpuWork work;
    for (const char* name : {"a", "b", "c", "d", "e"}) {
        work.AddPipeline(name);
    }
    EXPECT_EQ(work.Describe(), "5 new pipelines (a, b, c, d, ...), 0 new textures, 0.0 MB sent");
    for (int frame = 0; frame < 3; ++frame) {
        work.NextFrame();
    }
    EXPECT_EQ(work.Describe(), "0 new pipelines, 0 new textures, 0.0 MB sent");
}
