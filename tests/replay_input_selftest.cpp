#include "client/systems/replay/EditorCameraInput.hpp"
#include "client/systems/replay/ReplayPose.hpp"
#include <gtest/gtest.h>
#include <cmath>
#include <limits>

using namespace perlin::replay;
TEST(ReplayInput, MouseButtonsMoveTheCamera) {
    EditorCameraInput input;
    auto tick = [&](bool r, bool l, bool viewport, bool blocked, bool latched, bool captured,
                    bool wantCapture, bool wantLook) {
        const auto result = input.Update(r, l, viewport, blocked, latched, captured);
        EXPECT_EQ(result.capture, wantCapture);
        EXPECT_EQ(result.look, wantLook);
    };
    // A press outside the viewport never acquires camera control on crossing it.
    tick(true, false, false, false, false, false, false, false);
    tick(true, false, true, false, false, false, false, false);
    tick(false, false, true, false, false, false, false, false);
    tick(true, false, true, false, false, false, true, false);
    tick(true, false, true, false, false, true, true, true);
    // Modal opens while RMB is down. Closing it must not resume camera control.
    tick(true, false, true, true, false, true, false, false);
    tick(true, false, true, false, false, true, false, false);
    tick(false, false, true, false, false, false, false, false);
    tick(true, false, true, false, false, false, true, false);
    tick(true, false, true, false, false, true, true, true);
    // Left-button interactions cancel camera control.
    tick(true, true, true, false, false, true, false, false);
    tick(true, false, true, false, false, true, false, false);
    tick(false, false, true, false, false, false, false, false);
    tick(false, false, true, false, true, false, true, false);
    tick(false, false, true, false, true, true, true, true);
    input.Cancel();
    tick(false, false, true, true, false, true, false, false);
    tick(false, false, true, false, false, false, false, false);
}

TEST(ReplayInput, PosesComeFromTheAuthInput) {
    const Pose feet{12, 64, -4, 90, -10, true};
    const auto eye = StartEyePose(feet);
    EXPECT_TRUE(eye.known);
    EXPECT_NEAR(eye.y, (64 + perlin::kPlayerEyeHeight), .0001f);
    EXPECT_EQ(eye.x, feet.x);
    EXPECT_EQ(eye.z, feet.z);
    EXPECT_EQ(eye.yaw, feet.yaw);
    EXPECT_EQ(eye.pitch, feet.pitch);
    EXPECT_EQ(StartEyePose({}).y, 0);
    Record auth{Dir::ToServer, 10, 144, std::vector<uint8_t>(20)};
    float data[] = {-10, 90, 12, eye.y, -4};
    std::memcpy(auth.body.data(), data, sizeof data);
    Pose out{};
    EXPECT_TRUE(ReadAuthInputPose(auth, out));
    EXPECT_EQ(out.y, eye.y);
    EXPECT_EQ(out.yaw, 90);
    EXPECT_EQ(out.pitch, -10);
    auth.body.resize(19);
    EXPECT_FALSE(ReadAuthInputPose(auth, out));
    auth.body.resize(20);
    data[3] = std::numeric_limits<float>::quiet_NaN();
    std::memcpy(auth.body.data(), data, sizeof data);
    EXPECT_FALSE(ReadAuthInputPose(auth, out));
    auth.dir = Dir::ToClient;
    EXPECT_FALSE(ReadAuthInputPose(auth, out));
    auth.dir = Dir::ToServer;
    data[3] = eye.y;
    std::memcpy(auth.body.data(), data, sizeof data);
    auth.id = 145;
    EXPECT_FALSE(ReadAuthInputPose(auth, out));
    auth.id = 144;
    auth.dir = Dir::ToClient;
    EXPECT_FALSE(ReadAuthInputPose(auth, out));
}
