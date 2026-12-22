#ifdef NDEBUG
#undef NDEBUG
#endif
#include "client/systems/javashaders/ProjectionRange.hpp"
#include "client/systems/renderer/gpu/PackPresentationPolicy.hpp"
#include "client/systems/renderer/chunk/mesh/OverlayFace.hpp"
#include <cassert>
#include <initializer_list>
#include <cmath>
#include <limits>
#include <cstdio>

int main() {
    using namespace perlin::jshader;
    const auto real = PackProjectionRange(0.075f, 1500.0f, -1.0f, -0.15f);
    assert(real.nearPlane == 0.075f && real.farPlane == 1500.0f);
    const float n = 0.05f, f = 256.0f;
    const auto fromMatrix = PackProjectionRange(0, 0, -(f + n) / (f - n), -(2 * f * n) / (f - n));
    assert(std::abs(fromMatrix.nearPlane - n) < 1e-5f && std::abs(fromMatrix.farPlane - f) < 0.1f);
    const auto invalid = PackProjectionRange(std::numeric_limits<float>::quiet_NaN(), 1, -1, 0);
    assert(invalid.nearPlane == 0.05f && invalid.farPlane == 1024.0f);
    using namespace perlin::mesh_detail;
    const float v[4][3] = {{8, 0, 0}, {8, 0, 1}, {8, 1, 1}, {8, 1, 0}};
    for (int axis = 0; axis < 3; ++axis) {
        for (int sign : {-1, 1}) {
            int normal[3]{};
            normal[axis] = sign;
            float out[4][3];
            OffsetOverlayFace(v, normal, out);
            for (int i = 0; i < 4; ++i)
                for (int a = 0; a < 3; ++a)
                    assert(out[i][a] == v[i][a] + (a == axis ? sign * kOverlayDepthOffset : 0));
        }
    }
    using namespace perlin::gpu;
    assert(ChoosePackPresentation(false, false, false) == PackPresentation::Fallback);
    assert(ChoosePackPresentation(true, false, false) == PackPresentation::Fresh);
    for (int i = 0; i < 1000; ++i)
        assert(ChoosePackPresentation(false, true, false) == PackPresentation::Retain);
    assert(ChoosePackPresentation(true, true, false) == PackPresentation::Fresh);
    assert(ChoosePackPresentation(false, true, true) == PackPresentation::Fatal);
    std::puts("pack projection, overlay geometry and complete-frame presentation policy passed");
}
