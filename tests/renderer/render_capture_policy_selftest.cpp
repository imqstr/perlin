#include "client/systems/entity/NametagGlyphMesh.hpp"
#include "client/systems/renderer/gpu/passes/DepthClearPolicy.hpp"
#include <gtest/gtest.h>
#include <conduit/types.hpp>
#include "client/systems/gfx/QuadIndices.hpp"
#include <cstddef>
#include <span>
#include <cstdint>
#include <vector>

using namespace perlin;

namespace {
    TEST(RenderCapturePolicy, DepthLifetime) {
        struct Plan {
            bool active = true, temporal = false, sceneCopy = false, finalAA = false;
        };
        static_assert(gpu::ColorOnlyPost(Plan{}, 0, false, false));
        static_assert(!gpu::ColorOnlyPost(Plan{.active = false}, 0, false, false));
        static_assert(!gpu::ColorOnlyPost(Plan{.temporal = true}, 0, false, false));
        static_assert(!gpu::ColorOnlyPost(Plan{.sceneCopy = true}, 0, false, false));
        static_assert(!gpu::ColorOnlyPost(Plan{.finalAA = true}, 0, false, false));
        static_assert(!gpu::ColorOnlyPost(Plan{}, 2, false, false));
        static_assert(!gpu::ColorOnlyPost(Plan{}, 0, true, false));
        static_assert(!gpu::ColorOnlyPost(Plan{}, 0, false, true));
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

    TEST(RenderCapturePolicy, DepthDescriptors) {
        struct LegacyTextureDesc {
            float unrelated = 42.0f;
        };
        LegacyTextureDesc legacy;
        gpu::SetOptimizedDepthClear(legacy, true);
        EXPECT_EQ(legacy.unrelated, 42.0f);
        EXPECT_EQ(gpu::DepthClearValue(true), 0.0f);
        EXPECT_EQ(gpu::DepthClearValue(false), 1.0f);
        struct NewTextureDesc {
            float optimized_depth_clear = 1.0f;
        };
        NewTextureDesc current;
        gpu::SetOptimizedDepthClear(current, true);
        EXPECT_EQ(current.optimized_depth_clear, gpu::DepthClearValue(true));
        gpu::SetOptimizedDepthClear(current, false);
        EXPECT_EQ(current.optimized_depth_clear, gpu::DepthClearValue(false));
        // In the real descriptor, test the member when supplied by Conduit.
        const auto checkActual = []<class Desc>(Desc desc) {
            if constexpr (requires { desc.optimized_depth_clear; }) {
                EXPECT_EQ(desc.optimized_depth_clear, 1.0f);
                gpu::SetOptimizedDepthClear(desc, true);
                EXPECT_EQ(desc.optimized_depth_clear, 0.0f);
                gpu::SetOptimizedDepthClear(desc, false);
                EXPECT_EQ(desc.optimized_depth_clear, 1.0f);
            } else {
                gpu::SetOptimizedDepthClear(desc, true);
            }
        };
        checkActual(conduit::texture_desc{});
    }

    TEST(RenderCapturePolicy, NametagShadowsComeFirst) {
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
                ASSERT_EQ(indices.size(), expected.size());
                for (size_t i = 0; i < expected.size(); ++i) {
                    ASSERT_LT(indices[i], vertices.size());
                    ASSERT_EQ(vertices[indices[i]], expected[i]);
                }
            }
        }
    }
}
