#pragma once
#include "client/systems/gfx/FaceLight.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <glm/glm.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>

// The item that whirls over the screen when a totem is used. Bedrock Edition plays the same animation with
// the icon of an effect, for which Java Edition has no counterpart.
namespace perlin::ui {
    inline constexpr float kScreenAnimationSeconds = 2.0f;

    inline bool FlatScreenAnimation(bool totem, bool bedrockAnimations) {
        return bedrockAnimations || !totem;
    }

    // Both editions follow this curve: out quickly, a rest in the middle, and back.
    inline float ScreenAnimationAngle(float t) {
        const float t2 = t * t, t3 = t2 * t;
        return glm::pi<float>() * (10.25f * t3 * t2 - 24.95f * t2 * t2 + 25.5f * t3 - 13.8f * t2 + 4.0f * t);
    }

    inline glm::mat4 ScreenAnimationTurn(float yaw, float sway) {
        glm::mat4 m = glm::rotate(glm::mat4(1.0f), glm::radians(yaw), {0, 1, 0});
        m = glm::rotate(m, glm::radians(sway), {1, 0, 0});
        return glm::rotate(m, glm::radians(sway), {0, 0, 1});
    }

    // From the space of a "fixed" item, centred on the origin, to GUI pixels. `drift` is in -1..1 on both axes
    // and is chosen once for every totem.
    inline glm::mat4 JavaActivationPose(float t, int guiWidth, int guiHeight, const glm::vec2& drift) {
        const float angle = ScreenAnimationAngle(t);
        const float rise = std::sin(angle), aside = std::abs(std::sin(angle * 2.0f));
        const float size = 50.0f + 175.0f * rise;
        const glm::vec3 centre(
            static_cast<float>(guiWidth / 2) + drift.x * static_cast<float>(guiWidth / 4) * aside,
            static_cast<float>(guiHeight / 2) + drift.y * static_cast<float>(guiHeight / 4) * aside, -50.0f);
        return glm::translate(glm::mat4(1.0f), centre) *
               glm::scale(glm::mat4(1.0f), glm::vec3(size, -size, size)) *
               ScreenAnimationTurn(900.0f * std::abs(rise), 6.0f * std::cos(t * 8.0f));
    }

    // The light of Java's 3D items for a normal in GUI space, where y counts downwards.
    inline float JavaActivationLight(const glm::vec3& normal) {
        constexpr glm::vec3 l0(-0.93343929f, -0.26269471f, -0.24430018f);
        constexpr glm::vec3 l1(-0.10357137f, -0.97660684f, 0.18844643f);
        const float lit = std::max(0.0f, glm::dot(normal, l0)) + std::max(0.0f, glm::dot(normal, l1));
        return std::min(1.0f, lit * 0.6f + 0.4f);
    }

    struct FlatActivation {
        // Screen pixels of the top left, top right, bottom right and bottom left corners of the icon.
        std::array<glm::vec2, 4> corners{};
        float light = 0.0f;
    };

    // Measured from recordings of Bedrock Edition: a flat icon that hangs above its pivot, is stretched
    // sideways after it was turned, and enters with the curve two ticks in.
    inline FlatActivation BedrockActivation(float elapsed, float width, float height) {
        constexpr float start = 0.05f, stretch = 1.3f;
        const float t = start + elapsed;
        if (!(t >= start && t < 1.0f))
            return {};
        const float rise = std::sin(ScreenAnimationAngle(t));
        const float size = height * (0.00984f + 0.3106f * rise);
        const glm::vec2 pivot(width * 0.5f, height * (0.5f + 0.0347f));
        const glm::mat3 turn(ScreenAnimationTurn(900.0f * rise, -6.0f * std::cos(t * 8.0f)));
        constexpr glm::vec2 icon[4] = {{-0.5f, 0.75f}, {0.5f, 0.75f}, {0.5f, -0.25f}, {-0.5f, -0.25f}};
        FlatActivation out;
        for (size_t i = 0; i < out.corners.size(); i++) {
            const glm::vec3 p = turn * glm::vec3(icon[i], 0.0f) * size;
            out.corners[i] = pivot + glm::vec2(p.x * stretch, -p.y);
        }
        out.light = FaceLight(FaceShading::Bedrock, turn * glm::vec3(0, 0, -1));
        return out;
    }
}
