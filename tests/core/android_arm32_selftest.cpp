#include "util/RenderWorkerBudget.hpp"
#include "util/Platform.hpp"
#include "network/http/FastDownload.hpp"
#include "client/systems/gfx/MeshPlaneChannels.hpp"
#include <gtest/gtest.h>
#include <atomic>
#include <random>
#include <thread>

TEST(AndroidArm32, WorkersAndMemoryStayBounded) {
    using namespace perlin;
    for (unsigned c = 0; c <= 512; ++c) {
        const auto p = ChooseRenderWorkers(c, true, false, true);
        const auto base = ChooseRenderWorkers(c, true);
        EXPECT_GE(p.mesh, 1);
        EXPECT_LE(p.mesh, 2);
        EXPECT_LE(p.mesh, base.mesh);
        EXPECT_LE(p.decode, 1);
        EXPECT_LE(p.decode, base.decode);
        EXPECT_GE(p.generation, 1);
        EXPECT_LE(p.generation, 2);
        EXPECT_LE(p.generation, base.generation);
        EXPECT_GE(p.general, 1);
        EXPECT_LE(p.general, 2);
        EXPECT_LE(p.general, base.general);
        EXPECT_EQ(p.assets, 1);
        EXPECT_EQ(p.uploadBytes, (4ull << 20));
    }
    for (uint64_t b : {0ull, 1ull << 30, 2ull << 30, 4ull << 30, 32ull << 30, UINT64_MAX + 0ull}) {
        EXPECT_EQ(AddressSpaceTuningBytes(b, false), b);
        EXPECT_EQ(AddressSpaceTuningBytes(b, true), (b ? std::min<uint64_t>(b, 2ull << 30) : 2ull << 30));
        EXPECT_EQ(TerrainPageBytes(AddressSpaceTuningBytes(b, true), 8, true), (16ull << 20));
    }
    EXPECT_EQ(platform::RenderDistanceLimit(8), 8);
    EXPECT_EQ(platform::RenderDistanceLimit(128), (platform::kAndroidArm32 ? 16 : 128));
}

TEST(AndroidArm32, DownloadProgressIsAtomic) {
    using namespace perlin;
    download::Progress p;
    const uint64_t total = (5ull << 32) + 17;
    EXPECT_TRUE(download::ReportProgress(p, (1ull << 32) + 23, total));
    EXPECT_EQ(p.done, (1ull << 32) + 23);
    EXPECT_EQ(p.total, total);
    std::atomic<bool> finished = false;
    std::thread writer([&] {
        for (uint64_t i = 0; i < 100000; ++i)
            download::ReportProgress(p, (3ull << 32) | i, total);
        finished = true;
    });
    while (!finished.load()) {
        const auto done = p.done.load();
        EXPECT_TRUE(done == (1ull << 32) + 23 || (done >> 32) == 3);
        EXPECT_EQ(p.total, total);
    }
    writer.join();
    EXPECT_EQ(p.done, ((3ull << 32) | 99999));
    p.cancel = true;
    EXPECT_FALSE(download::ReportProgress(p, 0, 0));
    EXPECT_EQ(p.total, total);
    EXPECT_EQ(p.done, ((3ull << 32) | 99999));
}

TEST(AndroidArm32, QuadsContinueTheirChannels) {
    using namespace perlin;
    std::mt19937 random(12345);
    for (unsigned i = 0; i < 20000; ++i) {
        int16_t at[6], a[6], b[6], other[6], oa[6], ob[6];
        int dx = random() % 16, dy = random() % 16;
        for (int k = 0; k < 6; ++k) {
            at[k] = random() % 256;
            a[k] = oa[k] = static_cast<int>(random() % 511) - 255;
            b[k] = ob[k] = static_cast<int>(random() % 511) - 255;
            other[k] = static_cast<int16_t>(at[k] + dx * a[k] + dy * b[k]);
        }
        EXPECT_TRUE(mesh::ContinueChannels(at, a, b, other, oa, ob, dx, dy));
        other[random() % 6] ^= 1;
        EXPECT_FALSE(mesh::ContinueChannels(at, a, b, other, oa, ob, dx, dy));
    }
}
