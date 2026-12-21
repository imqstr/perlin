#pragma once
#include <cstdint>

namespace perlin::gpu {

    inline constexpr float kBloomKnee = 0.18f;

    // The four remaining UNORM taps contribute at most 4/32 per channel.
    // Leave a margin for float rounding at the soft knee. Zero disables rejection.
    constexpr float BloomPartialCutoff(float threshold, bool unorm) noexcept {
        return unorm ? threshold - kBloomKnee - 0.125f - 0.0001f : 0.0f;
    }

    struct PostEffectInputs {
        int width = 0;
        int height = 0;
        float renderScale = 1.0f;
        int upscaler = 0;
        int antiAliasing = 0;
        float bloom = 0.0f;
        float motionBlur = 0.0f;
        float menuBlur = 0.0f;
        bool disableUpscale = false;
        bool disableSsr = false;
        bool disableBloom = false;
        bool disableBlur = false;
        bool hasPostProgram = false;
        bool hasTemporalProgram = false;
        bool hasBloomProgram = false;
        bool postFailed = false;
        bool modEffect = false;
        bool packSceneCopyWanted = false;
        bool packRunning = false;
        bool javaActive = false;
        bool javaChainReady = false;
    };

    struct PostEffects {
        bool active = false;
        bool scaled = false;
        bool temporal = false;
        bool bloom = false;
        bool blur = false;
        bool sceneCopy = false;
        int w = 0;
        int h = 0;
    };

    // A spatial filter can be the final screen pass only when the separate
    // post pass would have done nothing but UNORM conversion and dithering.
    inline bool FuseSpatialOutput(bool spatial, bool compatibleTarget, bool builtins, bool otherEffects,
                                  bool disabled) noexcept {
        return spatial && compatibleTarget && builtins && !otherEffects && !disabled;
    }

    inline bool FuseFilteredOutput(bool spatial, bool temporal, bool sharpen, bool compatibleTarget,
                                   bool builtins, bool otherEffects, bool disabled) noexcept {
        return FuseSpatialOutput(spatial || (temporal && sharpen), compatibleTarget, builtins, otherEffects,
                                 disabled);
    }

    struct TemporalJitter {
        float clip[2] = {0, 0};
        float uv[2] = {0, 0};
        float x = 0;
        float y = 0;
    };

    PostEffects ChoosePostEffects(const PostEffectInputs& in);
    float Halton(uint32_t index, uint32_t base);
    TemporalJitter JitterFor(uint32_t frameIndex, int w, int h, bool originBottom);
    void ApplyJitter(float matrix[16], float ox, float oy);

}
