#include "client/systems/renderer/gpu/passes/PostEffectPlan.hpp"

#include <algorithm>
#include <cmath>

namespace perlin::gpu {

    PostEffects ChoosePostEffects(const PostEffectInputs& in) {
        constexpr float softeningBlur = 8.0f; // pixels
        PostEffects fx;
        fx.blur = (in.motionBlur > 0.001f || in.menuBlur > 0.01f) && !in.disableBlur && in.hasPostProgram;
        fx.softened = fx.blur && in.menuBlur >= softeningBlur && !in.disableUpscale && !in.postFailed &&
                      !in.packRunning && !in.javaActive && !in.javaChainReady;
        const float wanted = in.disableUpscale ? 1.0f : std::clamp(in.renderScale, 0.25f, 1.0f);
        const float scale = fx.softened ? std::min(wanted, 0.5f) : wanted;
        fx.scaled = scale < 0.999f;
        const auto scaledExtent = [scale](int pixels) {
            constexpr int minimumPixels = 32;
            return std::max(minimumPixels, static_cast<int>(std::lround(static_cast<float>(pixels) * scale)));
        };
        fx.w = fx.scaled ? scaledExtent(in.width) : in.width;
        fx.h = fx.scaled ? scaledExtent(in.height) : in.height;
        fx.temporal =
            !fx.softened && !in.disableUpscale && in.upscaler == upscaler::kTemporal && in.hasTemporalProgram;
        fx.bloom = in.bloom > 0.001f && !in.disableBloom && in.hasBloomProgram;
        fx.sceneCopy = in.packSceneCopyWanted && !in.disableSsr && !in.packRunning;
        fx.active = !in.postFailed && in.hasPostProgram &&
                    (fx.blur || fx.sceneCopy || fx.bloom || fx.scaled || fx.temporal || in.modEffect ||
                     (in.antiAliasing > 0 && !in.packRunning));
        if (in.javaActive && !in.postFailed && in.hasPostProgram)
            fx.active = true;
        if (in.javaChainReady) {
            fx.scaled = fx.bloom = fx.blur = false;
            fx.sceneCopy = true;
            fx.w = in.width;
            fx.h = in.height;
        }
        return fx;
    }

    float Halton(uint32_t index, uint32_t base) {
        float digitWeight = 1.0f;
        float value = 0.0f;
        while (index > 0) {
            digitWeight /= static_cast<float>(base);
            value += digitWeight * static_cast<float>(index % base);
            index /= base;
        }
        return value;
    }

    TemporalJitter JitterFor(uint32_t frameIndex, int width, int height, bool originBottom) {
        constexpr uint32_t sequenceLength = 16;
        const uint32_t index = (frameIndex % sequenceLength) + 1;
        TemporalJitter jitter;
        jitter.x = Halton(index, 2) - 0.5f;
        jitter.y = Halton(index, 3) - 0.5f;
        const float ySign = originBottom ? 1.0f : -1.0f;
        jitter.clip[0] = 2.0f * jitter.x / static_cast<float>(width);
        jitter.clip[1] = 2.0f * jitter.y / static_cast<float>(height);
        jitter.uv[0] = jitter.x / static_cast<float>(width);
        jitter.uv[1] = ySign * jitter.y / static_cast<float>(height);
        return jitter;
    }

    void ApplyJitter(float matrix[16], float offsetX, float offsetY) {
        for (int column = 0; column < 4; ++column) {
            const int start = column * 4;
            matrix[start] += offsetX * matrix[start + 3];
            matrix[start + 1] += offsetY * matrix[start + 3];
        }
    }

}
