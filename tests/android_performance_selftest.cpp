#include "client/systems/config/Options.hpp"
#include "client/systems/config/RenderResolution.hpp"
#include "client/systems/renderer/gpu/transfer/AtlasMipCache.hpp"
#include "util/AndroidPerformance.hpp"

#include "client/systems/diagnostics/AndroidFrameTimes.hpp"
#include <gtest/gtest.h>
#include <string_view>

TEST(AndroidPerformance, FrameTimesFollowTheSlowFrame) {
    using namespace perlin;
    diagnostics::AndroidFrameTimes times;
    EXPECT_EQ(times.Report()[0], 0) << "Empty stage sample produced a report";
    times.Add({2, 0, 0, 0.1, 0.3, 0.5, 0.2});
    times.Add({20, 1, 0, 0.1, 0.2, 0.5, 16});
    times.Add({5, 2, 0, 0.1, 0.1, 1.1, 0.3});
    const auto report = times.Report();
    EXPECT_EQ(times.count, 3) << "Slow frame timings mixed stages from different frames";
    EXPECT_EQ(times.worst.frame, 20);
    EXPECT_EQ(times.worst.acquire, 1);
    EXPECT_EQ(times.worst.present, 16);
    EXPECT_EQ(times.worst.hud, 0.2);
    EXPECT_TRUE(std::string_view(report.data()).contains("avg=9.000/1.000/0.000/0.100/0.200/0.700/5.500"))
        << "Android frame stages reported the wrong means";
}

TEST(AndroidPerformance, LowMemoryDevices) {
    using namespace perlin;
    constexpr uint64_t gib = 1ull << 30;
    EXPECT_TRUE(platform::NeedsLowMemoryProfile(4 * gib, false))
        << "4 GiB ARM64 must use conservative defaults";
    EXPECT_TRUE(platform::NeedsLowMemoryProfile(3 * gib, false)) << "3 GiB phones must qualify";
    EXPECT_TRUE(platform::NeedsLowMemoryProfile(8 * gib, true)) << "ARM32 still needs bounded memory";
    EXPECT_FALSE(platform::NeedsLowMemoryProfile(0, false)) << "Unknown RAM must not downgrade ARM64";
    EXPECT_FALSE(platform::NeedsLowMemoryProfile(4 * gib + 1, false))
        << "Larger devices keep the old profile";
}

TEST(AndroidPerformance, LowMemoryDefaults) {
    using namespace perlin;

    Options phone;
    phone.mobileTune = 5;
    phone.shadowQuality = 1;
    phone.ApplyLowMemoryAndroidDefaults();
    const auto graphics = GraphicsSettings::From(phone);
    EXPECT_EQ(phone.renderDistance, 4) << "Expensive defaults survived migration";
    EXPECT_FALSE(graphics.clouds);
    EXPECT_FALSE(graphics.ambientOcclusion);
    EXPECT_FALSE(graphics.cutoutLeaves);
    EXPECT_EQ(phone.shadowQuality, 0);
    const auto mode = resolution::Select(phone.renderResolution, phone.upscalerUserSelected, phone.upscaler,
                                         phone.upscaleSharpness);
    EXPECT_EQ(mode.scale, 0.5f)
        << "Default world rendering must use one quarter of the pixels with plain bilinear sampling";
    EXPECT_EQ(mode.upscaler, 4);
    EXPECT_EQ(mode.sharpness, 0.0f);
    phone.renderDistance = 8;
    phone.renderResolution = 100;
    phone.fancyGraphics = phone.clouds = true;
    phone.ApplyLowMemoryAndroidDefaults();
    EXPECT_EQ(phone.mobileTune, 6) << "A later user choice was reset";
    EXPECT_EQ(phone.renderDistance, 8);
    EXPECT_EQ(phone.renderResolution, 100);
    EXPECT_TRUE(phone.fancyGraphics);
    EXPECT_TRUE(phone.clouds);

    Options custom;
    custom.renderDistance = 3;
    custom.renderResolution = 35;
    custom.ApplyLowMemoryAndroidDefaults();
    EXPECT_EQ(custom.renderDistance, 3) << "Manual settings were increased";
    EXPECT_EQ(custom.renderResolution, 35);
    Options filter;
    filter.upscalerUserSelected = true;
    filter.upscaler = "temporal";
    filter.ApplyLowMemoryAndroidDefaults();
    EXPECT_EQ(filter.renderResolution, 100) << "Explicit filter changed";
    EXPECT_EQ(filter.upscaler, "temporal");
    Options pack;
    pack.shaderPack = "custom";
    pack.ApplyLowMemoryAndroidDefaults();
    EXPECT_EQ(pack.renderResolution, 100) << "Shader pack defaults changed";
    EXPECT_TRUE(pack.clouds);
    EXPECT_TRUE(pack.fancyGraphics);
}

TEST(AndroidPerformance, UploadBudgets) {
    using namespace perlin;

    for (unsigned cores : {1u, 4u, 8u, 16u}) {
        const auto budget = platform::AndroidRenderWorkers(cores, true);
        const auto normal = platform::AndroidRenderWorkers(cores, false);
        EXPECT_GE(budget.mesh, 1) << "Excessive concurrent workers";
        EXPECT_LE(budget.mesh, 2);
        EXPECT_EQ(budget.assets, 1);
        EXPECT_LE(budget.decode, 1);
        EXPECT_LE(budget.generation, 2);
        EXPECT_LE(budget.general, 2);
        EXPECT_EQ(budget.uploadBytes, 2 * 1024 * 1024) << "Incorrect upload budget";
        EXPECT_EQ(normal.uploadBytes, 4 * 1024 * 1024);
        EXPECT_TRUE(CanUploadMesh(0, budget.uploadBytes + 1, budget.uploadBytes, 0))
            << "Mesh upload cannot progress";
        EXPECT_FALSE(CanUploadMesh(budget.uploadBytes, 1, budget.uploadBytes, 1));
    }
    EXPECT_EQ(gpu::MipBatchSize(256 * 256 * 4, 1024, 2u << 20), 4) << "HD tiles must still make progress";
    EXPECT_EQ(gpu::MipBatchSize(16u << 20, 8, 2u << 20), 1);
}
