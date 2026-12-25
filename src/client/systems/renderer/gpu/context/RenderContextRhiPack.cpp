#include <algorithm>
#include <cstdlib>
#include <map>
#include <functional>
#include <set>
#include "util/Env.hpp"
#include "client/systems/renderer/gpu/context/RenderContextRhi.hpp"
#include "client/systems/renderer/gpu/passes/PostTargets.hpp"
#include <span>

#include <iostream>
#include "util/Log.hpp"

namespace perlin {
    int RenderContext_rhi::PackShadowLimit() const {
        if (const char* forced = PERLIN_ENV("PERLIN_PACK_SHADOW_RES"))
            return std::atoi(forced);
        switch (jpackShadowQuality) {
        case 0:
            return 512;
        case 1:
            return 1024;
        case 2:
            return deviceTier <= conduit::tier::low ? 1024 : 0;
        default:
            return 0;
        }
    }

    int RenderContext_rhi::PackShadowInterval() const {
        if (const char* forced = PERLIN_ENV("PERLIN_PACK_SHADOW_INTERVAL"))
            return std::max(1, std::atoi(forced));
        // Integrated GPUs are usually fill-rate limited with multipass Java
        // packs. Reuse the previous shadow map for an additional frame there.
        // A user-specified interval always takes precedence.
        return deviceTier <= conduit::tier::low ? 3 : 2;
    }

    bool RenderContext_rhi::AttachJavaPack() {
        if (!jpack)
            return false;
        jpack->SetFluidTiles(static_cast<int>(frame.waterTile), static_cast<int>(frame.waterFlowTile),
                             static_cast<int>(frame.lavaTile), static_cast<int>(frame.lavaFlowTile));

        jpackStamp++;
        const bool halfLight =
            conduit::has(gpu.Caps().format_support(conduit::format::rg16_float), conduit::format_use::vertex);
        const uint32_t stride = halfLight ? gpu::kCompactPackBytes : gpu::kPackVertexBytes;
        meshes.SetExtension(
            stride,
            [this, stride](const Tessellator& tess, std::vector<uint8_t>& out) -> std::span<const uint8_t> {
                if (tess.packStamp == jpackStamp.load() &&
                    tess.packVertices.size() == tess.Vertices().size() * stride)
                    return tess.packVertices;
                if (!jpack)
                    return {};
                jpack->Convert(tess, out);
                return out;
            });
        Tessellator::SetCaptureQuadInfo(true);
        jpackReady = false;
        jpackRetryFrames = 0;
        UpdateTerrainFormat();
        return true;
    }

    gpu::JavaPack::Config RenderContext_rhi::JavaPackConfig() const {
        gpu::JavaPack::Config config;
        config.path = jpackPath;
        config.options = jpackOptions;
        config.dimension = jpackDimension;
        config.blockName = blockNames;
        config.blockEmission = blockEmission;
        config.shadowResolutionLimit = PackShadowLimit();
        config.shadowInterval = PackShadowInterval();
        config.shadowCache = !PERLIN_ENV("PERLIN_PACK_NO_SHADOW_CACHE");
        return config;
    }

    bool RenderContext_rhi::SetJavaShaderPack(const std::string& path,
                                              const std::map<std::string, std::string>& options,
                                              std::string& error) {
        ClearJavaShaderPack();

        if (PERLIN_ENV("PERLIN_JAVA_BAKED"))
            return SetBakedJavaShaderPack(path, options, error);
        if (!initialized) {
            error = "renderer is not ready";
            return false;
        }
        if (atlasSource.empty() || atlasTiles <= 0) {
            error = "the block atlas is not loaded yet (join a world first, then enable the pack)";
            jpackError = error;
            return false;
        }
        jpackPath = path;
        jpackOptions = options;
        jpackError.clear();
        auto pack = std::make_unique<gpu::JavaPack>(gpu, meshes);
        if (!pack->Load(JavaPackConfig(), error)) {
            jpackError = error;
            jpackPath.clear();
            return false;
        }
        pack->SetAtlas(atlasSource.data(), tileSize, atlasTiles);
        {
            std::unique_lock jpackLock(jpackMutex);
            jpack = std::move(pack);
            AttachJavaPack();
        }
        return true;
    }

    bool RenderContext_rhi::BeginShaderSwitch() {
        // Copying into the presentable image needs copy-destination support on the swapchain.
        const auto api = gpu.Api();
        if (!initialized || (api != conduit::api::d3d12 && api != conduit::api::vulkan &&
                             api != conduit::api::metal && api != conduit::api::d3d11))
            return false;
        shaderHold.requested = true;
        shaderHold.captured = shaderHold.active = false;
        shaderHold.requestFrames = 0;
        return true;
    }

    void RenderContext_rhi::ShaderSwitchApplied(bool expectJavaPack) {
        if (!shaderHold.captured && !shaderHold.active)
            return; // a further switch during a hold keeps the same snapshot
        shaderHold.captured = false;
        shaderHold.active = true;
        shaderHold.expectJava = expectJavaPack;
        shaderHold.freshPackFrames = 0;
    }

    bool RenderContext_rhi::ShaderSwitchRendererReady() const {
        // Draws are skipped while their pipelines compile: wait until every created one is ready.
        if (shaderReloadPending || gpu.PipelinesPending())
            return false;
        if (shaderHold.expectJava)
            return (jpack && jpackReady && shaderHold.freshPackFrames >= 2) || !jpackError.empty();
        return !jpack;
    }

    void RenderContext_rhi::EndShaderSwitch() {
        shaderHold.requested = shaderHold.captured = shaderHold.active = false;
        if (shaderHold.image) {
            gpu.DestroyTexture(shaderHold.image); // deferred until in-flight frames finish
            shaderHold.image = {};
        }
        shaderHold.w = shaderHold.h = 0;
    }

    void RenderContext_rhi::HoldAtOverlay(conduit::command_list& list, const Target& screen) {
        ShaderHold& hold = shaderHold;
        if (!hold.requested && !hold.active)
            return;
        const auto copy = [&](conduit::texture_handle src, conduit::texture_handle dst) {
            gpu.Transition(list, src, conduit::state::copy_src);
            gpu.Transition(list, dst, conduit::state::copy_dst);
            conduit::texture_copy c;
            c.width = hold.w;
            c.height = hold.h;
            list.copy_texture(dst, src, std::span<const conduit::texture_copy>(&c, 1));
        };
        if (hold.requested) {
            if (!screen.color || !screen.w || !screen.h) {
                if (++hold.requestFrames > 3)
                    hold.requested = false; // give up: the switch applies without a hold
                return;
            }
            if (!hold.image || hold.w != screen.w || hold.h != screen.h ||
                hold.format != screen.colorFormat) {
                if (hold.image)
                    gpu.DestroyTexture(hold.image);
                hold.image =
                    post::MakeTarget(gpu, screen.w, screen.h, screen.colorFormat,
                                     conduit::texture_usage::sampled | conduit::texture_usage::copy_src |
                                         conduit::texture_usage::copy_dst,
                                     "shader switch hold");
                hold.w = screen.w;
                hold.h = screen.h;
                hold.format = screen.colorFormat;
            }
            if (!hold.image) {
                hold.requested = false;
                return;
            }
            copy(screen.color, hold.image);
            hold.requested = false;
            hold.captured = true;
            return;
        }
        // A resized window has no matching snapshot: show the live output instead.
        if (hold.w != screen.w || hold.h != screen.h || hold.format != screen.colorFormat) {
            EndShaderSwitch();
            return;
        }
        copy(hold.image, screen.color);
    }

    void RenderContext_rhi::ClearJavaShaderPack() {
        InvalidatePresentedHistory();
        ClearBakedJavaShaderPack();
        if (!jpack && jpackPath.empty())
            return;
        const bool had = jpack != nullptr;
        {
            std::unique_lock jpackLock(jpackMutex);
            jpack.reset();
        }
        jpackReady = false;
        jpackRetryFrames = 0;
        jpackGathered = false;
        jpackPath.clear();
        Tessellator::SetCaptureQuadInfo(false);

        if (initialized && had) {
            meshes.SetExtension(0, {});
            UpdateTerrainFormat();
        }
    }

    void RenderContext_rhi::SetJavaShaderPackDimension(const std::string& folder) {
        if (folder == jpackDimension)
            return;
        jpackDimension = folder;
        if (!jpack || jpackPath.empty())
            return;
        InvalidatePresentedHistory();
        jpackError.clear();
        jpackGathered = false;
        auto pack = std::make_unique<gpu::JavaPack>(gpu, meshes);
        std::unique_lock jpackLock(jpackMutex);
        pack->LoadDimension(JavaPackConfig(), *jpack);
        jpack = std::move(pack);
        AttachJavaPack();
    }

    std::vector<JavaPackOption> RenderContext_rhi::JavaShaderPackOptions() const {
        std::vector<JavaPackOption> out;
        if (!jpack || !jpack->Instance())
            return out;
        const jshader::ShaderPackInstance& inst = *jpack->Instance();
        std::map<std::string, const jshader::ShaderOption*> byName;
        for (const jshader::ShaderOption& o : inst.Options())
            if (o.kind != jshader::ShaderOption::Kind::Const &&
                (o.kind == jshader::ShaderOption::Kind::Toggle || !o.values.empty()))
                byName[o.name] = &o;
        std::set<std::string> done;
        auto emit = [&](const std::string& name, const std::string& group) {
            const auto it = byName.find(name);
            if (it == byName.end() || !done.insert(name).second)
                return;
            const jshader::ShaderOption& o = *it->second;
            JavaPackOption r;
            r.name = o.name;
            r.group = group;
            const std::string label = inst.Lang("option." + o.name);
            r.label = label.empty() ? o.name : label;
            const std::string tip = inst.Lang("option." + o.name + ".comment");
            r.comment = tip.empty() ? o.comment : tip;
            r.toggle = o.kind == jshader::ShaderOption::Kind::Toggle;
            const auto ov = inst.Overrides().find(o.name);
            if (r.toggle) {
                bool on = o.defaultOn;
                if (ov != inst.Overrides().end())
                    on = ov->second == "true" || ov->second == "1" || ov->second == "on";
                r.current = on ? "true" : "false";
                r.values = {"false", "true"};
            } else {
                r.current = ov != inst.Overrides().end() ? ov->second : o.defaultValue;
                r.values = o.values;
            }
            out.push_back(std::move(r));
        };

        std::set<std::string> visiting;
        std::function<void(const std::string&, const std::string&)> walk = [&](const std::string& key,
                                                                               const std::string& title) {
            if (!visiting.insert(key).second)
                return;
            for (const std::string& w : jshader::SplitWords(inst.RawProps().Get(key))) {
                if (w.size() > 2 && w.front() == '[' && w.back() == ']') {
                    const std::string sub = w.substr(1, w.size() - 2);
                    const std::string t = inst.Lang("screen." + sub);
                    walk("screen." + sub, t.empty() ? sub : t);
                } else if (w != "<empty>" && w != "<profile>" && w != "*" && !w.starts_with("<profile")) {
                    emit(w, title);
                }
            }
            visiting.erase(key);
        };
        walk("screen", "");
        if (byName.size() != done.size()) {
            for (const auto& kv : byName)
                emit(kv.first, "Other");
        }
        return out;
    }
}
