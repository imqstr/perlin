#include "client/systems/renderer/gpu/passes/PostEffectPlan.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <random>

using namespace perlin::gpu;

namespace {
    static_assert(upscale_shader::SpatialMode(1) == 0.0f);
    static_assert(upscale_shader::SpatialMode(2) == 1.0f);
    static_assert(upscale_shader::SpatialMode(3) == 1.0f);
    static_assert(upscale_shader::SpatialMode(4) == 3.0f);
    static_assert(upscale_shader::SpatialMode(-1) == 1.0f);
    static_assert(upscale_shader::kSharpen == 2.0f);

    // Pin the persisted IDs independently of the production filter constants.
    constexpr int temporalFilter = 3;
    constexpr int bilinearFilter = 4;
    int failures = 0;

    void Check(bool ok, const char* what) {
        if (!ok) {
            std::printf("FAIL %s\n", what);
            failures++;
        }
    }

    float RefHalton(uint32_t index, uint32_t base) {
        float fraction = 1.0f, result = 0.0f;
        while (index > 0) {
            fraction /= static_cast<float>(base);
            result += fraction * static_cast<float>(index % base);
            index /= base;
        }
        return result;
    }

    PostEffects Reference(const PostEffectInputs& in) {
        PostEffects plan;
        const float scale = in.disableUpscale ? 1.0f : std::clamp(in.renderScale, 0.25f, 1.0f);
        plan.scaled = scale < 0.999f;
        plan.w = plan.scaled
                     ? std::max(32, static_cast<int>(std::lround(static_cast<float>(in.width) * scale)))
                     : in.width;
        plan.h = plan.scaled
                     ? std::max(32, static_cast<int>(std::lround(static_cast<float>(in.height) * scale)))
                     : in.height;
        plan.temporal = !in.disableUpscale && in.upscaler == temporalFilter && in.hasTemporalProgram;
        plan.bloom = in.bloom > 0.001f && !in.disableBloom && in.hasBloomProgram;
        plan.blur = (in.motionBlur > 0.001f || in.menuBlur > 0.01f) && !in.disableBlur && in.hasPostProgram;
        plan.sceneCopy = in.packSceneCopyWanted && !in.disableSsr && !in.packRunning;
        plan.active = !in.postFailed &&
                      (plan.blur || plan.sceneCopy || plan.bloom || plan.scaled || plan.temporal ||
                       in.modEffect || (in.antiAliasing > 0 && !in.packRunning)) &&
                      in.hasPostProgram;
        if (in.javaActive && !in.postFailed && in.hasPostProgram)
            plan.active = true;
        if (in.javaChainReady) {
            plan.scaled = plan.bloom = plan.blur = false;
            plan.sceneCopy = true;
            plan.w = in.width;
            plan.h = in.height;
        }
        return plan;
    }

    bool Same(const PostEffects& a, const PostEffects& b) {
        return a.active == b.active && a.scaled == b.scaled && a.temporal == b.temporal &&
               a.bloom == b.bloom && a.blur == b.blur && a.sceneCopy == b.sceneCopy && a.w == b.w &&
               a.h == b.h;
    }

    void CheckBloomRejection() {
        Check(BloomPartialCutoff(0.82f, false) == 0.0f, "HDR must retain all bloom samples");
        for (int i = 0; i <= 1024; ++i) {
            const float threshold = 0.82f - 0.12f * (i / 1024.0f);
            const float cutoff = BloomPartialCutoff(threshold, true);
            // Worst case for every rejected channel, including all-white corners.
            const float brightest = std::nextafter(cutoff, 0.0f) + (1.0f + 1.0f + 1.0f + 1.0f) * 0.03125f;
            Check(cutoff > 0.0f && (brightest - threshold) + kBloomKnee <= 0.0f, "bloom rejection bound");
        }
    }

    void CheckRandomPlans() {
        std::mt19937 rng(31337);
        std::uniform_real_distribution<float> unit(0.0f, 1.2f);
        for (int trial = 0; trial < 50000; trial++) {
            PostEffectInputs in;
            in.width = 320 + static_cast<int>(rng() % 3000);
            in.height = 200 + static_cast<int>(rng() % 2000);
            in.renderScale = unit(rng) * 1.2f;
            in.upscaler = static_cast<int>(rng() % 5);
            in.antiAliasing = static_cast<int>(rng() % 4);
            in.bloom = rng() % 2 ? unit(rng) * 0.01f : 0.0f;
            in.motionBlur = rng() % 2 ? unit(rng) * 0.01f : 0.0f;
            in.menuBlur = rng() % 2 ? unit(rng) * 0.02f : 0.0f;
            in.disableUpscale = rng() % 8 == 0;
            in.disableSsr = rng() % 8 == 0;
            in.disableBloom = rng() % 8 == 0;
            in.disableBlur = rng() % 8 == 0;
            in.hasPostProgram = rng() % 4 != 0;
            in.hasTemporalProgram = rng() % 2;
            in.hasBloomProgram = rng() % 2;
            in.postFailed = rng() % 6 == 0;
            in.packSceneCopyWanted = rng() % 2;
            in.packRunning = rng() % 3 == 0;
            in.javaActive = rng() % 3 == 0;
            in.javaChainReady = rng() % 5 == 0;
            Check(Same(Reference(in), ChoosePostEffects(in)), "post effects match original");
            if (failures > 10)
                break;
        }
    }

    void CheckPluginActivation() {
        PostEffectInputs in;
        in.width = 1280;
        in.height = 720;
        in.hasPostProgram = true;
        Check(!ChoosePostEffects(in).active, "no offscreen pass for inactive plugin effect");
        in.modEffect = true;
        Check(ChoosePostEffects(in).active, "plugin effect enables offscreen pass");
        in.postFailed = true;
        Check(!ChoosePostEffects(in).active, "failed post chain is not used");
        in.postFailed = false;
        in.hasPostProgram = false;
        Check(!ChoosePostEffects(in).active, "missing shader does not activate post chain");
    }

    void CheckAntiAliasingAndScaling() {
        PostEffectInputs in;
        in.width = 1280;
        in.height = 720;
        in.hasPostProgram = true;
        for (int quality : {1, 2, 4, 8, 16}) {
            in.antiAliasing = quality;
            Check(ChoosePostEffects(in).active && !ChoosePostEffects(in).scaled,
                  "AA works at native resolution without an upscaler");
        }
        in.antiAliasing = 0;
        in.upscaler = bilinearFilter;
        in.renderScale = 0.5f;
        Check(ChoosePostEffects(in).active && ChoosePostEffects(in).scaled,
              "bilinear upscaler works without AA");
        in.antiAliasing = 4;
        in.disableUpscale = true;
        Check(ChoosePostEffects(in).active && !ChoosePostEffects(in).scaled,
              "disabling upscale does not disable AA");
    }

    void CheckTemporalJitter() {
        for (uint32_t frame = 0; frame < 200; frame++) {
            const uint32_t index = (frame % 16) + 1;
            const float jx = RefHalton(index, 2) - 0.5f, jy = RefHalton(index, 3) - 0.5f;
            for (bool originBottom : {false, true}) {
                const float ySign = originBottom ? 1.0f : -1.0f;
                const TemporalJitter jitter = JitterFor(frame, 1280, 720, originBottom);
                Check(jitter.clip[0] == 2.0f * jx / 1280.0f && jitter.clip[1] == 2.0f * jy / 720.0f &&
                          jitter.uv[0] == jx / 1280.0f && jitter.uv[1] == ySign * jy / 720.0f,
                      "jitter matches original");
            }
        }
        Check(JitterFor(0, 100, 100, true).x == JitterFor(16, 100, 100, true).x,
              "jitter sequence repeats every 16 frames");

        float projection[16] = {};
        for (int column = 0; column < 4; column++)
            projection[column * 4 + 3] = static_cast<float>(column + 1);
        ApplyJitter(projection, 0.5f, -0.25f);
        Check(projection[0] == 0.5f && projection[4] == 1.0f && projection[1] == -0.25f &&
                  projection[13] == -1.0f && projection[5] == -0.5f,
              "projection jitter offsets x and y");
    }
}

int main() {
    CheckBloomRejection();
    CheckRandomPlans();
    CheckPluginActivation();
    CheckAntiAliasingAndScaling();
    CheckTemporalJitter();
    if (failures == 0)
        std::printf("post_effects_selftest OK\n");
    return failures == 0 ? 0 : 1;
}
