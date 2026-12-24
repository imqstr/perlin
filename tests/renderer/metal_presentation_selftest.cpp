#include "client/systems/renderer/gpu/device/MetalPresentation.hpp"

#include <gtest/gtest.h>

TEST(MetalPresentation, OlderSwapchainsReportNothing) {
    using perlin::gpu::MetalPresentation;
    struct Legacy {
    } legacy;
    MetalPresentation::Configure(legacy);
    EXPECT_EQ(MetalPresentation::TakeDisplayed(), -1);
}

TEST(MetalPresentation, CountsPresentedFrames) {
    using perlin::gpu::MetalPresentation;

    struct Swapchain {
        bool async_acquire = false;
        void (*on_presented)(bool) noexcept = nullptr;
    } sc;
    MetalPresentation::Configure(sc);
    EXPECT_TRUE(sc.async_acquire);
    EXPECT_TRUE(sc.on_presented);
    sc.on_presented(false);
    EXPECT_EQ(MetalPresentation::TakeDisplayed(), 0);
    sc.on_presented(true);
    sc.on_presented(false);
    sc.on_presented(true);
    EXPECT_EQ(MetalPresentation::TakeDisplayed(), 2);
    EXPECT_EQ(MetalPresentation::TakeDisplayed(), -1);
}
