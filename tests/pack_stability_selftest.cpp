#ifdef NDEBUG
#undef NDEBUG
#endif
#include "client/systems/javashaders/ProjectionRange.hpp"
#include "client/systems/renderer/gpu/pack/PackPresentationPolicy.hpp"
#include "client/systems/renderer/chunk/mesh/OverlayFace.hpp"
#include <cassert>
#include <initializer_list>
#include <cmath>
#include <limits>
#include <cstdio>

namespace {
    void CheckProjectionRange() {
        using namespace perlin::jshader;
        const auto real = PackProjectionRange(0.075f, 1500.0f, -1.0f, -0.15f);
        assert(real.nearPlane == 0.075f && real.farPlane == 1500.0f);
        const float nearPlane = 0.05f, farPlane = 256.0f;
        const auto fromMatrix = PackProjectionRange(0, 0, -(farPlane + nearPlane) / (farPlane - nearPlane),
                                                    -(2 * farPlane * nearPlane) / (farPlane - nearPlane));
        assert(std::abs(fromMatrix.nearPlane - nearPlane) < 1e-5f &&
               std::abs(fromMatrix.farPlane - farPlane) < 0.1f);
        const auto invalid = PackProjectionRange(std::numeric_limits<float>::quiet_NaN(), 1, -1, 0);
        assert(invalid.nearPlane == 0.05f && invalid.farPlane == 1024.0f);
    }
    void CheckOverlayOffset() {
        using namespace perlin::mesh_detail;
        const float face[4][3] = {{8, 0, 0}, {8, 0, 1}, {8, 1, 1}, {8, 1, 0}};
        for (int axis = 0; axis < 3; ++axis) {
            for (int sign : {-1, 1}) {
                int normal[3]{};
                normal[axis] = sign;
                float offsetFace[4][3];
                OffsetOverlayFace(face, normal, offsetFace);
                for (int vertex = 0; vertex < 4; ++vertex)
                    for (int component = 0; component < 3; ++component)
                        assert(offsetFace[vertex][component] ==
                               face[vertex][component] +
                                   (component == axis ? sign * kOverlayDepthOffset : 0));
            }
        }
    }
    void CheckPresentation() {
        using namespace perlin::gpu;
        static_assert(ChoosePackPresentation(true, true, true) == PackPresentation::Fresh);
        static_assert(ChoosePackPresentation(true, false, true) == PackPresentation::Fresh);
        static_assert(ChoosePackPresentation(false, false, true) == PackPresentation::Fatal);
        assert(ChoosePackPresentation(false, false, false) == PackPresentation::Fallback);
        assert(ChoosePackPresentation(true, false, false) == PackPresentation::Fresh);
        for (int i = 0; i < 1000; ++i)
            assert(ChoosePackPresentation(false, true, false) == PackPresentation::Retain);
        assert(ChoosePackPresentation(true, true, false) == PackPresentation::Fresh);
        assert(ChoosePackPresentation(false, true, true) == PackPresentation::Fatal);
    }
}
int main() {
    CheckProjectionRange();
    CheckOverlayOffset();
    CheckPresentation();
    std::puts("pack projection, overlay geometry and complete-frame presentation policy passed");
}
