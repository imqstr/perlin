#pragma once
#include <conduit/device.hpp>

namespace perlin::gpu {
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
