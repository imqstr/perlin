#pragma once
#include <array>
#include <cmath>

namespace perlin {
    struct BlockTransform {
        float rotation[3] = {0, 0, 0};
        float translation[3] = {0, 0, 0};
        float scale[3] = {1, 1, 1};
    };

    namespace block_transform {
        using Mat3 = std::array<std::array<float, 3>, 3>;

        inline Mat3 Identity() {
            return {{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}};
        }
        inline Mat3 Mul(const Mat3& a, const Mat3& b) {
            Mat3 r{};
            for (int i = 0; i < 3; i++)
                for (int j = 0; j < 3; j++)
                    for (int k = 0; k < 3; k++)
                        r[i][j] += a[i][k] * b[k][j];
            return r;
        }
        inline Mat3 Rx(float a) {
            const float c = std::cos(a), s = std::sin(a);
            return {{{1, 0, 0}, {0, c, -s}, {0, s, c}}};
        }
        inline Mat3 Ry(float a) {
            const float c = std::cos(a), s = std::sin(a);
            return {{{c, 0, s}, {0, 1, 0}, {-s, 0, c}}};
        }
        inline Mat3 Rz(float a) {
            const float c = std::cos(a), s = std::sin(a);
            return {{{c, -s, 0}, {s, c, 0}, {0, 0, 1}}};
        }
        inline Mat3 BedrockRotation(const float r[3]) {
            constexpr float kRad = 3.14159265358979f / 180.0f;
            return Mul(Rz(r[2] * kRad), Mul(Ry(-r[1] * kRad), Rx(-r[0] * kRad)));
        }

        inline Mat3 TransformRotation(const float r[3]) {
            constexpr float kRad = 3.14159265358979f / 180.0f;
            return Mul(Rz(r[2] * kRad), Mul(Ry(r[1] * kRad), Rx(r[0] * kRad)));
        }
        inline void Apply(const Mat3& m, const float pivot[3], float v[3]) {
            const float d[3] = {v[0] - pivot[0], v[1] - pivot[1], v[2] - pivot[2]};
            for (int i = 0; i < 3; i++)
                v[i] = pivot[i] + m[i][0] * d[0] + m[i][1] * d[1] + m[i][2] * d[2];
        }

        inline void Place(const Mat3& rotation, const float translation[3], const float scale[3],
                          float point[3]) {
            constexpr float centre[3] = {0.5f, 0.5f, 0.5f};
            for (int i = 0; i < 3; ++i)
                point[i] = centre[i] + (point[i] - centre[i]) * scale[i];
            Apply(rotation, centre, point);
            for (int i = 0; i < 3; ++i)
                point[i] += translation[i] / 16.0f;
        }
    }
}
