#include "client/platform/sdl/DisplayMetrics.hpp"
#include <gtest/gtest.h>
#include <atomic>
#include <limits>

TEST(DisplayMetrics, PixelsFromDips) {
    using namespace perlin::display;

    EXPECT_EQ(PixelsFromDips(1280, 720, 96), (Extent{1280, 720})) << "100% DPI";
    EXPECT_EQ(PixelsFromDips(1280, 720, 120), (Extent{1600, 900})) << "125% DPI";
    EXPECT_EQ(PixelsFromDips(1280, 720, 144), (Extent{1920, 1080})) << "150% DPI";
    EXPECT_EQ(PixelsFromDips(1280, 720, 192), (Extent{2560, 1440})) << "200% DPI";
    EXPECT_EQ(PixelsFromDips(1280, 720, 288), (Extent{3840, 2160})) << "300% DPI";
    EXPECT_EQ(PixelsFromDips(1001, 667, 120), (Extent{1251, 834})) << "fractional extent rounding";
    EXPECT_FALSE(PixelsFromDips(0, 720, 144).Valid()) << "minimized window";
    EXPECT_FALSE(PixelsFromDips(100, 100, 0).Valid()) << "zero DPI";
    EXPECT_FALSE(PixelsFromDips(100, 100, std::numeric_limits<double>::infinity()).Valid()) << "invalid DPI";
    EXPECT_FALSE(PixelsFromDips(1e20, 720, 144).Valid());
}

TEST(DisplayMetrics, PointerCoordinates) {
    using namespace perlin::display;
    const Metrics m{{1001, 667}, {1251, 834}, 1.25f};
    EXPECT_EQ(m.X(1001), 1251) << "independent axis mapping";
    EXPECT_EQ(m.Y(667), 834);
    EXPECT_EQ(m.X(500.5f), 625.5f) << "pointer midpoint";
    EXPECT_EQ(m.Y(333.5f), 417);
    const Metrics windows{{1920, 1080}, {1920, 1080}, 1.5f};
    EXPECT_EQ(windows.X(960), 960) << "Windows physical coordinates must not scale twice";
    EXPECT_EQ(windows.Y(540), 540);
    const Metrics retina{{1440, 900}, {2880, 1800}, 2};
    EXPECT_EQ(retina.X(720), 1440) << "Retina mapping";
    EXPECT_EQ(retina.Y(450), 900);
}

TEST(DisplayMetrics, ExtentIsAtomic) {
    using namespace perlin::display;
    std::atomic<uint64_t> extent{Pack({3840, 2160})};
    EXPECT_EQ(Unpack(extent.load()), (Extent{3840, 2160})) << "atomic framebuffer snapshot";
    extent.store(Pack({2160, 3840}));
    EXPECT_EQ(Unpack(extent.load()), (Extent{2160, 3840})) << "orientation change";
}
