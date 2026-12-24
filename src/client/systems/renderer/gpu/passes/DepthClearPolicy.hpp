#pragma once

#include <span>

namespace perlin::gpu {
    // A scaled world can finish on the tile when post-processing only needs color.
    // Copies and later attachment loads are tracked separately in the stage list.
    template <class Plan>
    constexpr bool ColorOnlyUpscale(const Plan& plan, int antiAliasing, bool customPipeline,
                                    bool generate) noexcept {
        return plan.active && plan.scaled && !plan.temporal && !plan.sceneCopy && !plan.finalAA &&
               !antiAliasing && !customPipeline && !generate;
    }

    template <class Stage, class Handle>
    constexpr bool DiscardAfterPass(std::span<const Stage> following, Handle depth, bool transient) {
        for (const Stage& next : following) {
            if (next.kind == Stage::Kind::Occlusion)
                return false;
            if (next.kind == Stage::Kind::Copy) {
                if (next.copySrc == depth || next.copyDst == depth)
                    return false;
                continue;
            }
            if (next.target.depth == depth)
                return next.clearDepth;
            if (!transient)
                return false;
        }
        return transient;
    }

    constexpr float DepthClearValue(bool reversed) noexcept {
        return reversed ? 0.0f : 1.0f;
    }

    // Older Conduit checkouts do not expose an optimized depth clear value.
    // The actual depth clear is unchanged on those versions.
    template <class TextureDesc>
    constexpr void SetOptimizedDepthClear(TextureDesc& desc, bool reversed) noexcept {
        if constexpr (requires { desc.optimized_depth_clear = 0.0f; })
            desc.optimized_depth_clear = DepthClearValue(reversed);
    }
}
