#include "client/systems/camera/Camera.hpp"
#include "client/systems/hand/ScreenFire.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <vector>

using namespace perlin;

namespace {
    constexpr float kNear = 1e-4f;

    Camera looking(float yaw, float pitch) {
        Camera camera;
        camera.yaw = yaw + 90.0f;
        camera.pitch = -pitch;
        return camera;
    }

    hand::ScreenFire fireSeenBy(const Camera& camera) {
        return hand::bedrockScreenFire(camera.RelativeView(), camera.yaw - 90.0f, -camera.pitch);
    }

    std::vector<glm::vec3> inPicture(const hand::ScreenFire& fire) {
        std::vector<glm::vec3> out;
        for (const UiVertex& vertex : fire.vertices) {
            out.emplace_back(fire.model * glm::vec4(vertex.x, vertex.y, vertex.z, 1.0f));
        }
        return out;
    }

    void expectNear(const glm::vec3& a, const glm::vec3& b, const char* what) {
        EXPECT_NEAR(a.x, b.x, kNear) << what;
        EXPECT_NEAR(a.y, b.y, kNear) << what;
        EXPECT_NEAR(a.z, b.z, kNear) << what;
    }

    TEST(ScreenFire, BedrockBoxAroundTheEye) {
        const hand::ScreenFire fire = fireSeenBy(looking(0.0f, 0.0f));
        ASSERT_EQ(fire.vertices.size(), 5u * 4u) << "four sides and the bottom, no top";
        const auto points = inPicture(fire);
        const float corner = 0.7f * std::sqrt(2.0f);
        int seam = 0;
        for (size_t i = 0; i < points.size(); ++i) {
            const bool top = fire.vertices[i].y > 0.0f;
            EXPECT_NEAR(points[i].y, top ? 0.2f : -1.2f, kNear);
            if (i < 16) {
                EXPECT_EQ(fire.vertices[i].v, top ? 0.0f : 1.0f) << "the flames stand upright";
            }
            EXPECT_NEAR(glm::length(glm::vec2(points[i].x, points[i].z)), corner, kNear);
            seam += i < 16 && std::abs(points[i].x) < kNear && points[i].z < 0.0f;
        }
        EXPECT_EQ(seam, 4) << "two sides meet in the middle of the picture";
    }

    TEST(ScreenFire, BedrockStaysBeforeTheEyes) {
        const auto still = inPicture(fireSeenBy(looking(0.0f, 0.0f)));
        for (const glm::vec2 look : {glm::vec2(73.0f, 0.0f), glm::vec2(-120.0f, 40.0f),
                                     glm::vec2(180.0f, -65.0f), glm::vec2(12.0f, 89.0f)}) {
            const auto turned = inPicture(fireSeenBy(looking(look.x, look.y)));
            for (size_t i = 0; i < still.size(); ++i) {
                expectNear(turned[i], still[i], "the flames turn with the player");
            }
        }
    }

    TEST(ScreenFire, BedrockFollowsTheWalk) {
        const auto still = inPicture(fireSeenBy(looking(0.0f, 0.0f)));
        const glm::vec3 step(0.04f, -0.07f, 0.0f);
        Camera camera = looking(180.0f, 0.0f);
        camera.viewEffect = glm::translate(glm::mat4(1.0f), step);
        auto walking = inPicture(fireSeenBy(camera));
        for (size_t i = 0; i < still.size(); ++i) {
            expectNear(walking[i], still[i], "facing north the step cancels out");
        }
        camera.yaw -= 180.0f;
        walking = inPicture(fireSeenBy(camera));
        for (size_t i = 0; i < still.size(); ++i) {
            expectNear(walking[i], still[i] + glm::vec3(2.0f * step.x, 0.0f, 0.0f),
                       "facing south the flames slide sideways");
        }
    }

    TEST(ScreenFire, Opacity) {
        const hand::ScreenFire bedrock = fireSeenBy(looking(0.0f, 0.0f));
        for (const UiVertex& vertex : bedrock.vertices) {
            EXPECT_EQ(vertex.abgr, 0xE6FFFFFFu) << "nine tenths of the plain texture";
        }
        EXPECT_FLOAT_EQ(bedrock.alphaCutoff, 0.45f);
    }

    TEST(ScreenFire, JavaCrossedSheets) {
        const hand::ScreenFire fire = hand::javaScreenFire();
        ASSERT_EQ(fire.vertices.size(), 2u * 4u);
        const auto points = inPicture(fire);
        const auto centre = [&](size_t sheet) {
            return (points[sheet * 4] + points[sheet * 4 + 1] + points[sheet * 4 + 2] +
                    points[sheet * 4 + 3]) /
                   4.0f;
        };
        const float turn = glm::radians(10.0f);
        const glm::vec3 right(0.24f + 0.5f * std::sin(turn), -0.3f, -0.5f * std::cos(turn));
        expectNear(centre(0), right, "one sheet on the right");
        expectNear(centre(1), {-right.x, right.y, right.z}, "its mirror on the left");
    }
}
