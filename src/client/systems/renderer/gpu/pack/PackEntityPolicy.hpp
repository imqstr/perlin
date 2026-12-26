#pragma once
#include <conduit/types.hpp>
#include <cstdint>
namespace perlin::gpu {
    constexpr bool ReversePackWinding(float modelDeterminant) {
        return modelDeterminant >= 0.0f;
    }
    // Mirrored models swap two corners, so that gl_FrontFacing is true on the outside of every
    // model. Packs flip the normal of a back face.
    constexpr int PackCorner(int corner, float modelDeterminant) {
        return ReversePackWinding(modelDeterminant) || corner == 0 ? corner : 3 - corner;
    }
    // The caller chose the culled side for the unswapped corners.
    constexpr conduit::cull_mode PackCull(conduit::cull_mode cull, float modelDeterminant) {
        if (cull == conduit::cull_mode::none || ReversePackWinding(modelDeterminant))
            return cull;
        return cull == conduit::cull_mode::back ? conduit::cull_mode::front : conduit::cull_mode::back;
    }
    constexpr float PackTangentSign(float bitangentDot) {
        return bitangentDot < 0.0f ? -1.0f : 1.0f;
    }
    // A fallback textured program must not replace the normals/material G-buffers
    // with the enchantment overlay. Explicit pack glint programs keep their own outputs.
    constexpr bool PackGlintWritesAttachment(bool explicitProgram, int colorIndex) {
        return explicitProgram || colorIndex == 0;
    }
}
