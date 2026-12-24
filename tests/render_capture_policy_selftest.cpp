#include "client/systems/entity/NametagGlyphMesh.hpp"
#include "client/systems/renderer/gpu/passes/DepthClearPolicy.hpp"
#include <conduit/types.hpp>
#include "client/systems/gfx/QuadIndices.hpp"
#include <cstddef>
#include <span>
#include <cstdint>
#include <iostream>
#include <vector>

using namespace perlin;

namespace {
    void CheckDepthLifetime() {
        struct Plan {
            bool active = true, scaled = true, temporal = false, sceneCopy = false, finalAA = false;
        };
        static_assert(gpu::ColorOnlyUpscale(Plan{}, 0, false, false));
        static_assert(!gpu::ColorOnlyUpscale(Plan{.temporal = true}, 0, false, false));
        static_assert(!gpu::ColorOnlyUpscale(Plan{.sceneCopy = true}, 0, false, false));
        static_assert(!gpu::ColorOnlyUpscale(Plan{.finalAA = true}, 0, false, false));
        static_assert(!gpu::ColorOnlyUpscale(Plan{}, 2, false, false));
        static_assert(!gpu::ColorOnlyUpscale(Plan{}, 0, true, false));
        static_assert(!gpu::ColorOnlyUpscale(Plan{}, 0, false, true));
        struct Stage {
            enum class Kind { Pass, Copy, Occlusion } kind = Kind::Pass;
            struct {
                int depth = 0;
            } target;
            int copySrc = 0, copyDst = 0;
            bool clearDepth = false;
        };
        constexpr Stage output[] = {{}, {.target = {2}}};
        constexpr Stage reload[] = {{}, {.target = {1}}};
        constexpr Stage clear[] = {{}, {.target = {1}, .clearDepth = true}};
        constexpr Stage copy[] = {{}, {.kind = Stage::Kind::Copy, .copySrc = 1}};
        constexpr Stage copyDestination[] = {{.kind = Stage::Kind::Copy, .copyDst = 1}};
        constexpr Stage unrelatedCopy[] = {{.kind = Stage::Kind::Copy, .copySrc = 2, .copyDst = 3}};
        constexpr Stage cull[] = {{}, {.kind = Stage::Kind::Occlusion}};
        static_assert(gpu::DiscardAfterPass(std::span<const Stage>(output), 1, true));
        static_assert(!gpu::DiscardAfterPass(std::span<const Stage>(output), 1, false));
        static_assert(!gpu::DiscardAfterPass(std::span<const Stage>(reload), 1, true));
        static_assert(gpu::DiscardAfterPass(std::span<const Stage>(clear), 1, true));
        static_assert(!gpu::DiscardAfterPass(std::span<const Stage>(copy), 1, true));
        static_assert(!gpu::DiscardAfterPass(std::span<const Stage>(copyDestination), 1, true));
        static_assert(gpu::DiscardAfterPass(std::span<const Stage>(unrelatedCopy), 1, true));
        static_assert(!gpu::DiscardAfterPass(std::span<const Stage>(cull), 1, true));
    }

    int CheckDepthDescriptors() {
        struct LegacyTextureDesc {
            float unrelated = 42.0f;
        };
        LegacyTextureDesc legacy;
        gpu::SetOptimizedDepthClear(legacy, true);
        if (legacy.unrelated != 42.0f || gpu::DepthClearValue(true) != 0.0f ||
            gpu::DepthClearValue(false) != 1.0f)
            return 1;
        struct NewTextureDesc {
            float optimized_depth_clear = 1.0f;
        };
        NewTextureDesc current;
        gpu::SetOptimizedDepthClear(current, true);
        if (current.optimized_depth_clear != gpu::DepthClearValue(true))
            return 2;
        gpu::SetOptimizedDepthClear(current, false);
        if (current.optimized_depth_clear != gpu::DepthClearValue(false))
            return 3;
        // In the real descriptor, test the member when supplied by Conduit.
        const auto checkActual = []<class Desc>(Desc desc) {
            if constexpr (requires { desc.optimized_depth_clear; }) {
                if (desc.optimized_depth_clear != 1.0f)
                    return false;
                gpu::SetOptimizedDepthClear(desc, true);
                if (desc.optimized_depth_clear != 0.0f)
                    return false;
                gpu::SetOptimizedDepthClear(desc, false);
                if (desc.optimized_depth_clear != 1.0f)
                    return false;
            } else {
                gpu::SetOptimizedDepthClear(desc, true);
            }
            return true;
        };
        if (!checkActual(conduit::texture_desc{}))
            return 4;
        return 0;
    }

    int CheckNametagOrder(unsigned& checks) {
        constexpr uint32_t shadowBase = 1000;
        constexpr uint32_t foregroundBase = 2000;
        constexpr uint32_t quad[] = {0, 1, 2, 0, 2, 3};
        for (bool shadow : {false, true}) {
            for (uint32_t glyphs = 0; glyphs < 128; ++glyphs) {
                std::vector<uint32_t> vertices, foreground, expected;
                for (uint32_t g = 0; g < glyphs; ++g)
                    for (uint32_t v = 0; v < 4; ++v) {
                        if (shadow)
                            vertices.push_back(shadowBase + g * 4 + v);
                        foreground.push_back(foregroundBase + g * 4 + v);
                    }
                if (shadow)
                    for (uint32_t g = 0; g < glyphs; ++g)
                        for (uint32_t i : quad)
                            expected.push_back(shadowBase + g * 4 + i);
                for (uint32_t g = 0; g < glyphs; ++g)
                    for (uint32_t i : quad)
                        expected.push_back(foregroundBase + g * 4 + i);
                entity::FinishNametagGlyphs(vertices, foreground);
                const uint32_t quads = static_cast<uint32_t>(vertices.size() / 4);
                std::vector<uint32_t> indices(quads * 6);
                WriteQuadIndices(indices.data(), 0, quads);
                if (indices.size() != expected.size())
                    return 5;
                for (size_t i = 0; i < expected.size(); ++i) {
                    if (indices[i] >= vertices.size() || vertices[indices[i]] != expected[i])
                        return 6;
                    ++checks;
                }
            }
        }
        return 0;
    }
}

int main() {
    CheckDepthLifetime();
    if (const int failure = CheckDepthDescriptors())
        return failure;
    unsigned checks = 0;
    if (const int failure = CheckNametagOrder(checks))
        return failure;
    std::cout << checks << " ordered nametag index comparisons and depth clear policies passed\n";
}
