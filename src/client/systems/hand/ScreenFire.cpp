#include "client/systems/hand/ScreenFire.hpp"

#include "client/systems/hand/PoseMath.hpp"

#include <array>
#include <cstdint>

namespace perlin::hand {
    namespace {
        constexpr float kFireAlpha = 0.9f;
        constexpr uint32_t kFireColor = static_cast<uint32_t>(kFireAlpha * 255.0f + 0.5f) << 24 | 0xFFFFFFu;

        // Corners of the texture: top left, top right, bottom right, bottom left.
        using Face = std::array<glm::vec3, 4>;

        void addFace(ScreenFire& fire, const Face& face) {
            constexpr glm::vec2 corners[] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
            for (size_t i = 0; i < face.size(); ++i) {
                fire.vertices.push_back(
                    {face[i].x, face[i].y, face[i].z, kFireColor, corners[i].x, corners[i].y});
            }
        }
    }

    ScreenFire bedrockScreenFire(const glm::mat4& view, float yaw, float pitch) {
        // A box around the eye that is open at the top.
        constexpr Face faces[] = {
            {{{-1, 1, 1}, {1, 1, 1}, {1, -1, 1}, {-1, -1, 1}}},
            {{{-1, 1, -1}, {1, 1, -1}, {1, -1, -1}, {-1, -1, -1}}},
            {{{-1, 1, -1}, {-1, 1, 1}, {-1, -1, 1}, {-1, -1, -1}}},
            {{{1, 1, -1}, {1, 1, 1}, {1, -1, 1}, {1, -1, -1}}},
            {{{-1, -1, 1}, {1, -1, 1}, {1, -1, -1}, {-1, -1, -1}}},
        };
        ScreenFire fire;
        for (const Face& face : faces) {
            addFace(fire, face);
        }
        const glm::mat4 world = T(-view[3].x, -view[3].y, -view[3].z) * Ry(-yaw) * Rx(pitch) * Ry(45.0f) *
                                T(0.0f, -0.5f, 0.0f) * S(0.7f);
        fire.model = view * world;
        // The game discards half transparent texels before it applies the opacity.
        fire.alphaCutoff = 0.5f * kFireAlpha;
        return fire;
    }

    ScreenFire javaScreenFire() {
        ScreenFire fire;
        for (const float side : {-1.0f, 1.0f}) {
            const glm::mat4 place = T(side * -0.24f, -0.3f, 0.0f) * Ry(side * 10.0f);
            const auto at = [&](float x, float y) {
                return glm::vec3(place * glm::vec4(x, y, -0.5f, 1.0f));
            };
            addFace(fire, {at(0.5f, 0.5f), at(-0.5f, 0.5f), at(-0.5f, -0.5f), at(0.5f, -0.5f)});
        }
        return fire;
    }
}
