#pragma once
#include <conduit/device.hpp>

namespace perlin::gpu {
    // Drawing may go on in the open pass when the next one keeps its attachments and their contents.
    inline bool PackContinuesPass(const conduit::rendering_desc& open, const conduit::rendering_desc& next) {
        if (open.color_count != next.color_count || open.depth.texture != next.depth.texture ||
            open.depth.read_only != next.depth.read_only)
            return false;
        for (uint32_t i = 0; i < next.color_count; ++i)
            if (open.colors[i].texture != next.colors[i].texture ||
                next.colors[i].load != conduit::load_op::load)
                return false;
        return !next.depth.texture || next.depth.load == conduit::load_op::load;
    }

    // Nothing can see the old contents of a target when an opaque pass over all of it, without images,
    // writes every output everywhere.
    constexpr bool PackOverwritesTargets(size_t targets, uint32_t fullOutputs, uint32_t silentOutputs,
                                         uint32_t images) {
        const uint32_t all = targets < 32 ? (1u << targets) - 1 : ~0u;
        return (fullOutputs & all) == all && !(silentOutputs & all) && !images;
    }

    struct PackTargetChoice {
        bool valid = false;
        bool fallback = false;
        bool linear = false;
    };

    // Packed targets must not be demoted to half float. A nearest sampler
    // preserves precision where the backend permits unfilterable textures.
    inline constexpr PackTargetChoice ChooseExactPackTarget(conduit::format_use use, bool linear,
                                                            bool requireFilterable) {
        using conduit::format_use;
        const bool filterable = conduit::has(use, format_use::sampled_linear);
        if (!conduit::has(use, format_use::sampled) || !conduit::has(use, format_use::color_target) ||
            (requireFilterable && !filterable))
            return {};
        return {true, false, linear && filterable};
    }

    inline constexpr PackTargetChoice ChoosePackTarget(conduit::format_use requested,
                                                       conduit::format_use halfFloat, bool linear,
                                                       bool checkFilter, bool needsMipBlit = false) {
        using conduit::format_use;
        const auto usable = [needsMipBlit](format_use f) {
            return conduit::has(f, format_use::sampled) && conduit::has(f, format_use::color_target) &&
                   conduit::has(f, format_use::blendable) &&
                   (!needsMipBlit || conduit::has(f, format_use::mip_blit));
        };
        const auto filterable = [](format_use f) {
            return conduit::has(f, format_use::sampled_linear);
        };
        // Preserve requested precision when usable. Float textures that lack
        // linear filtering can make a WebGL sampler incomplete even for texelFetch.
        if (usable(requested) && (!checkFilter || !linear || filterable(requested)))
            return {true, false, linear};
        if (usable(halfFloat) && (!checkFilter || !linear || filterable(halfFloat)))
            return {true, true, linear};
        if (usable(requested))
            return {true, false, false};
        if (usable(halfFloat))
            return {true, true, false};
        return {};
    }
}
