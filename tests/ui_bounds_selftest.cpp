#include "client/systems/renderer/gpu/passes/UiBounds.hpp"
#include <array>
#include <cstring>
#include <random>

int main() {
    std::array<perlin::UiVertex, 1024> vertices{};
    std::mt19937 random(8437);
    std::uniform_real_distribution<float> coord(-128.0f, 128.0f);
    const auto matches = [&](uint32_t count) {
        float expected[4], actual[4];
        perlin::gpu::ScalarSphere(vertices.data(), count, expected);
        perlin::gpu::UiSphere(vertices.data(), count, actual);
        return std::memcmp(expected, actual, sizeof(actual)) == 0;
    };
    if (!matches(0) || !matches(16))
        return 1;
    for (uint32_t n = 1; n <= vertices.size(); ++n) {
        vertices[n - 1] = {coord(random), coord(random), coord(random), 0, 0, 0};
        if (!matches(n))
            return 2;
    }
    for (auto& vertex : vertices)
        vertex.z = -0.0f;
    return matches(1024) ? 0 : 3;
}
