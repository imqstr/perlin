#include "client/systems/player/PlayerFov.hpp"
#include <gtest/gtest.h>
#include <bit>
#include <cmath>
#include <cstdint>
#include <limits>
#include "player_fov_reference.hpp"

using namespace perlin;

namespace {
    float Float(uint32_t bits) {
        return std::bit_cast<float>(bits);
    }
}

TEST(PlayerFov, LegacyBedrockTargets) {
    // Retain legacy native Bedrock target vectors as an independent reference;
    // they are no longer used by the Java-style production camera.
    for (const auto& r : targetReferences)
        EXPECT_EQ(
            std::bit_cast<uint32_t>(MovementFovTarget(Float(r.speed), Float(r.walk), r.flying, r.slowness)),
            r.target)
            << "legacy Bedrock target changed";
}

TEST(PlayerFov, JavaTargets) {
    EXPECT_NEAR(JavaMovementFovTarget(.1f, .1f, false), 1.0f, 0.00001f) << "walking neutral";
    EXPECT_NEAR(JavaMovementFovTarget(.13f, .1f, false), 1.15f, 0.00001f);
    EXPECT_NEAR(JavaMovementFovTarget(.12f, .1f, false), 1.1f, 0.00001f) << "speed I";
    EXPECT_NEAR(JavaMovementFovTarget(.156f, .1f, false), 1.28f, 0.00001f) << "speed I + sprint";
    EXPECT_NEAR(JavaMovementFovTarget(.085f, .1f, false), .925f, 0.00001f) << "slowness I";
    EXPECT_NEAR(JavaMovementFovTarget(.1f, .1f, true), 1.1f, 0.00001f);
    EXPECT_NEAR(JavaMovementFovTarget(.13f, .1f, true), 1.265f, 0.00001f) << "flying + sprint";
    EXPECT_NEAR(JavaMovementFovTarget(.1f, .1f, false, 0), 1.0f, 0.00001f) << "bow start";
    EXPECT_NEAR(JavaMovementFovTarget(.1f, .1f, false, 10), .9625f, 0.00001f) << "bow half";
    EXPECT_NEAR(JavaMovementFovTarget(.1f, .1f, false, 20), .85f, 0.00001f) << "bow fully drawn";
    EXPECT_NEAR(JavaMovementFovTarget(.1f, .1f, false, 999), .85f, 0.00001f) << "bow capped";
    EXPECT_NEAR(JavaMovementFovTarget(.13f, .1f, false, -1, true, 0), .1f, 0.00001f)
        << "spyglass bypasses effects toggle";
    EXPECT_NEAR(JavaMovementFovTarget(.13f, .1f, false, -1, false, 0), 1.0f, 0.00001f) << "effects disabled";
    EXPECT_NEAR(JavaMovementFovTarget(.13f, .1f, false, -1, false, .5f), 1.075f, 0.00001f)
        << "Java effect interpolation";
    EXPECT_NEAR(JavaFluidFovFactor(true, true), 6.f / 7.f, 0.00001f) << "fluid FOV";
    EXPECT_EQ(JavaFluidFovFactor(true, false), 1) << "fluid off";
    EXPECT_EQ(JavaFluidFovFactor(false, true), 1);
}

TEST(PlayerFov, EasesInTicks) {
    PlayerFov fov;
    EXPECT_EQ(fov.Sample(0.5f), 1) << "initial FOV";
    fov.Tick(1.15f);
    EXPECT_NEAR(fov.Sample(0), 1, 0.00001f) << "first sprint tick";
    EXPECT_NEAR(fov.Sample(.5f), 1.0375f, 0.00001f);
    EXPECT_NEAR(fov.Sample(1), 1.075f, 0.00001f);
    fov.Tick(1.15f);
    EXPECT_NEAR(fov.Sample(1), 1.1125f, 0.00001f) << "second sprint tick";
    fov.Tick(1);
    EXPECT_NEAR(fov.Sample(1), 1.05625f, 0.00001f);
    fov.Tick(100);
    EXPECT_EQ(fov.Sample(1), 1.5f) << "upper camera clamp";
    fov.Tick(-100);
    EXPECT_NEAR(fov.Sample(1), .1f, 0.00001f) << "lower camera clamp";
    fov.Reset();
    EXPECT_EQ(fov.Sample(0), 1) << "session reset";
    EXPECT_EQ(fov.Sample(1), 1);
}

TEST(PlayerFov, FrameRateDoesNotChangeTheTicks) {
    PlayerFov low, high;
    for (float target : {1.f, 1.15f, 1.28f, .85f, .1f, 1.f}) {
        low.Tick(target);
        high.Tick(target);
        for (int i = 0; i < 12; ++i)
            (void)high.Sample(i / 12.f);
        EXPECT_EQ(low.Sample(.5f), high.Sample(.5f)) << "sampling at high FPS changes tick state";
    }
}

TEST(PlayerFov, IgnoresABadWalkingSpeed) {
    for (float bad :
         {0.f, -1.f, std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity()})
        EXPECT_TRUE(std::isfinite(JavaMovementFovTarget(.1f, bad, false)))
            << "bad walking attribute poisons FOV";
}

TEST(PlayerFov, PartialTicksAreBounded) {
    PlayerFov fov;
    fov.Tick(1.15f);
    fov.Tick(1.15f);
    fov.Tick(1);
    fov.Tick(100);
    fov.Tick(-100);
    fov.Reset();
    EXPECT_EQ(fov.Sample(-1), fov.Sample(0)) << "partial tick bounds";
    EXPECT_EQ(fov.Sample(2), fov.Sample(1));
}
