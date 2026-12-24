#pragma once
#include "client/systems/gfx/Tessellator.hpp"
#include <cstddef>
#include <cstdint>

namespace perlin::gpu {
    inline bool CompleteFaceSplit(const std::array<uint32_t, kFaceGroups>& faces, uint32_t count) noexcept {
        uint64_t sum = 0;
        for (uint32_t n : faces)
            sum += n;
        return sum == count;
    }

    template <class Section> uint8_t PreparedFaceSplits(const Section& sec) noexcept {
        uint8_t mask = 0;
        if (sec.split) {
            for (RenderLayer layer : {RenderLayer::Solid, RenderLayer::CutoutCull}) {
                const auto slot = static_cast<size_t>(layer);
                const int split = SplitSlot(layer);
                if (CompleteFaceSplit(sec.faces[static_cast<size_t>(split)], sec.count[slot]))
                    mask |= static_cast<uint8_t>(1u << split);
            }
        }
        return mask;
    }

    template <class Section> bool HasCompleteFaceSplit(const Section& sec, RenderLayer layer) noexcept {
        const int split = SplitSlot(layer);
        if (split < 0 || !sec.split)
            return false;
        // Sections constructed without upload metadata still use validation.
        if (sec.validFaceSplits != 0xffu)
            return (sec.validFaceSplits & (1u << split)) != 0;
        return CompleteFaceSplit(sec.faces[static_cast<size_t>(split)],
                                 sec.count[static_cast<size_t>(layer)]);
    }
}
