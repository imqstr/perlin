#pragma once
#include <string_view>
#include <initializer_list>

namespace perlin::jshader {
    enum class ParticleOrder { Automatic, Before, Mixed, After };

    constexpr ParticleOrder ParseParticleOrder(std::string_view value) {
        if (value == "before")
            return ParticleOrder::Before;
        if (value == "mixed")
            return ParticleOrder::Mixed;
        if (value == "after")
            return ParticleOrder::After;
        return ParticleOrder::Automatic;
    }

    constexpr ParticleOrder EffectiveParticleOrder(ParticleOrder order, bool deferred) {
        if (order != ParticleOrder::Automatic)
            return order;
        return deferred ? ParticleOrder::After : ParticleOrder::Mixed;
    }

    constexpr bool ParticleBefore(ParticleOrder order, bool translucent) {
        return order == ParticleOrder::Before || (order == ParticleOrder::Mixed && !translucent);
    }

    constexpr bool ShadowComposite(std::string_view name) {
        return name.starts_with("shadowcomp");
    }

    constexpr int ShadowColorIndex(std::string_view name) {
        if (name == "shadowcolor" || name == "shadowcolor0")
            return 0;
        return name == "shadowcolor1" ? 1 : -1;
    }

    constexpr int PassBufferIndex(std::string_view program, std::string_view buffer, int colorIndex) {
        const bool shadowPass =
            ShadowComposite(program) || program == "shadow" || program.starts_with("shadow_");
        return shadowPass ? ShadowColorIndex(buffer) : colorIndex;
    }

    // Draw partitioning may change draw IDs, primitive IDs, or the base of a vertex/instance ID.
    // Also keep unordered GPU draws away from programmable primitive expansion and side effects.
    constexpr bool DrawPartitionIndependent(std::string_view text) {
        for (const auto token :
             {"gl_DrawID", "gl_PrimitiveID", "gl_VertexID", "gl_BaseVertex", "gl_BaseInstance", "imageStore",
              "imageAtomic", "atomic", "buffer ", "gl_FragDepth"})
            if (text.find(token) != std::string_view::npos)
                return false;
        return true;
    }
}
