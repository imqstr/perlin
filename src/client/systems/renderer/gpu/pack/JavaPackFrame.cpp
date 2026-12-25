#include "client/systems/renderer/gpu/pack/FeedbackPoolPlan.hpp"
#include "client/systems/renderer/gpu/pack/PackAttachmentRouting.hpp"
#include "client/systems/renderer/gpu/pack/PackTargetPolicy.hpp"
#include "client/systems/renderer/gpu/pack/PackFrameWork.hpp"
#include "client/systems/renderer/gpu/pack/PackEntityPolicy.hpp"
#include "client/systems/renderer/gpu/pack/JavaPack.hpp"
#include "client/systems/javashaders/Biomes.hpp"
#include "util/Log.hpp"

#include "client/systems/javashaders/GlslangBridge.hpp"
#include "client/systems/javashaders/WebGpuTranslator.hpp"
#include "client/systems/javashaders/PackSource.hpp"
#include "client/systems/javashaders/PackTextureUtil.hpp"
#include "client/systems/javashaders/ShaderUsage.hpp"
#include "client/systems/renderer/gpu/pack/JavaProgramCache.hpp"
#include "client/systems/javashaders/GlslTokens.hpp"
#include "client/systems/renderer/gpu/pack/PackConvert.hpp"
#include "client/systems/renderer/gpu/pack/PackSkyMesh.hpp"
#include "util/ThreadPool.hpp"
#include "util/FileIo.hpp"

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <limits>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <regex>

#include "client/systems/renderer/gpu/pack/ProgramHelpers.hpp"

namespace perlin::gpu {
    using namespace pack_detail;
    namespace {
        void ToGlDepth(const float* in, float* out) {
            std::memcpy(out, in, sizeof(float) * 16);
            for (int c = 0; c < 4; c++)
                out[c * 4 + 2] = 2.0f * in[c * 4 + 2] - in[c * 4 + 3];
        }
    }

    bool JavaPack::GeneratePackMips(conduit::command_list& list, conduit::texture_handle tex) {
        const auto* desc = gpu.Dev().get_desc(tex);
        if (!desc)
            return false;
        if (desc->mips <= 1 || mipValidity.valid(tex))
            return true;
        FinishPass(list);
        if (!BuildSampledMips(gpu, list, tex)) {
            lastError = "shader pack mipmap generation failed";
            return false;
        }
        mipValidity.generated(tex);
        return true;
    }

    bool JavaPack::PreparePassMips(conduit::command_list& list, const jshader::ProgramSource* source) {
        if (!source)
            return true;
        for (size_t i = 0; i < source->colorMips.size(); ++i) {
            if (!source->colorMips[i])
                continue;
            const Buffer& b = bufs[i];
            if (!b.used || !GeneratePackMips(list, b.tex[b.cur])) {
                lastError = source->name + ": failed to generate colortex" + std::to_string(i) + " mipmaps";
                return false;
            }
        }
        return true;
    }

    bool JavaPack::RunPass(conduit::command_list& list, const std::string& passName, bool toBackbuffer,
                           const Output& out) {
        GpuMark(list, passName);
        Program* p = GetProgram(passName, toBackbuffer);
        if (!p) {
            if (lastError.empty() && programs.contains(KeyFor(passName, toBackbuffer)))
                lastError = passName + ": required shader pass unavailable";
            return false;
        }
        const jshader::ProgramConfig* pc = config.Find(passName);
        const float scale = pc && pc->hasScale ? pc->scale : 1.0f;
        const bool shadowPass = jshader::ShadowComposite(passName);
        uint32_t rw = width, rh = height;
        static thread_local std::vector<conduit::texture_handle> targets;
        targets.clear();
        PipeState st;
        st.scene = false;
        if (toBackbuffer) {
            rw = out.width;
            rh = out.height;
            targets.push_back(out.color);
            st.colors[0] = out.colorFormat;
            st.colorCount = 1;
        } else if (shadowPass) {
            rw = rh = static_cast<uint32_t>(config.shadowMapResolution);
            if (!ResolvePackAttachments(
                    p->attachments, 2, conduit::max_color_targets,
                    [&](int i) {
                        return shadowColorAlt[i];
                    },
                    targets)) {
                lastError = passName + ": missing or invalid shadow composite attachment";
                return false;
            }
            if (targets.empty())
                return true;
            for (const auto target : targets) {
                const auto* td = gpu.Dev().get_desc(target);
                if (!td)
                    return false;
                st.colors[st.colorCount++] = td->format;
            }
        } else {
            if (p->attachments.size() > conduit::max_color_targets) {
                lastError = passName + ": too many color attachments";
                return false;
            }
            for (int idx : p->attachments) {
                if (idx < 0 || idx >= jshader::kMaxColorTex) {
                    lastError = passName + ": invalid color attachment index";
                    return false;
                }
                Buffer& b = bufs[static_cast<size_t>(idx)];
                // Reflection can expose implicit MRT outputs beyond the pack's
                // draw-buffer tag. Initialize an unexpected alternate on first use.
                if (b.used && b.tex[0] && !b.tex[1] && !b.asImage) {
                    const auto* desc = gpu.Dev().get_desc(b.tex[0]);
                    if (!desc)
                        return false;
                    constexpr auto usage =
                        conduit::texture_usage::color_target | conduit::texture_usage::sampled |
                        conduit::texture_usage::copy_src | conduit::texture_usage::copy_dst;
                    b.tex[1] = MakeTexture(b.w, b.h, desc->format, usage, "pack color alternate", desc->mips);
                    if (!b.tex[1]) {
                        lastError = passName + ": failed to allocate alternate color target";
                        return false;
                    }
                    b.needsAlternate = true;
                    b.pendingClear = true;
                }
                const auto target = b.tex[1 - b.cur];
                if (!b.used || !target || std::ranges::find(targets, target) != targets.end()) {
                    lastError = passName + ": missing or duplicate color attachment";
                    return false;
                }
                targets.push_back(target);
                const conduit::texture_desc* td = gpu.Dev().get_desc(b.tex[1 - b.cur]);
                st.colors[st.colorCount++] = td ? td->format : conduit::format::rgba8_unorm;
            }
            if (targets.empty())
                return true;
            const Buffer& b0 = bufs[static_cast<size_t>(
                std::max(0, std::min(p->attachments[0], jshader::kMaxColorTex - 1)))];
            rw = b0.w;
            rh = b0.h;
            for (int idx : p->attachments) {
                const Buffer& b = bufs[static_cast<size_t>(idx)];
                if (b.w != rw || b.h != rh) {
                    lastError = passName + ": color attachments have different sizes";
                    return false;
                }
            }
        }
        const auto fraction = [](float x) {
            return std::isfinite(x) ? std::clamp(x, 0.0f, 1.0f) : 0.0f;
        };
        const uint32_t vx = std::min(rw - 1, static_cast<uint32_t>(rw * fraction(pc ? pc->offsetX : 0.0f)));
        const uint32_t vy = std::min(rh - 1, static_cast<uint32_t>(rh * fraction(pc ? pc->offsetY : 0.0f)));
        const uint32_t vw = std::max(1u, std::min(rw - vx, static_cast<uint32_t>(rw * fraction(scale))));
        const uint32_t vh = std::max(1u, std::min(rh - vy, static_cast<uint32_t>(rh * fraction(scale))));
        if (pc && pc->blend.set && !pc->blend.off) {
            st.blend = true;
            st.src = GlFactor(pc->blend.src);
            st.dst = GlFactor(pc->blend.dst);
            st.srcA = GlFactor(pc->blend.srcA);
            st.dstA = GlFactor(pc->blend.dstA);
        }
        const conduit::pipeline_handle pipe = PipelineFor(*p, st);
        if (!pipe || !PreparePassMips(list, p->source.get()))
            return false;
        const bool wholeTarget = vx == 0 && vy == 0 && vw == rw && vh == rh;
        const bool overwrites =
            wholeTarget && !st.blend && (!pc || pc->blendPerBuffer.empty()) && p->drawnPipeline == pipe &&
            PackOverwritesTargets(targets.size(), p->fullOutputs, p->silentMask, p->imageMask);
        const conduit::bind_group_handle textures = Textures(list, *p, targets);
        if (!textures) {
            if (lastError.empty())
                lastError = passName + ": texture binding failed";
            return false;
        }

        static const std::vector<std::array<float, 4>> clears = {{0, 0, 0, 1}};
        jshader::PackDrawState d;
        const float mv[16] = {2, 0, 0, 0, 0, 2, 0, 0, 0, 0, 1, 0, -1, -1, 0, 1};
        std::memcpy(d.modelView, mv, sizeof(mv));
        d.viewHeight = static_cast<int>(rh);
        if (!BindUniforms(list, *p, d, false))
            return false;
        // Keep the full attachment clear even for a scaled viewport, blend or discard.
        // BeginPass treats a negative sentinel as LOAD for untouched MRT slots.
        static thread_local std::vector<std::array<float, 4>> firstWrites;
        firstWrites.clear();
        if (!toBackbuffer && !shadowPass) {
            for (size_t slot = 0; slot < p->attachments.size(); ++slot) {
                Buffer& b = bufs[static_cast<size_t>(p->attachments[slot])];
                if (b.alternateUse == AlternateUse::None && targets[slot] == b.tex[1])
                    b.alternateUse = overwrites ? AlternateUse::Overwritten : AlternateUse::Visible;
                if (b.pendingClear && targets[slot] == b.tex[1]) {
                    b.pendingClear = false;
                    if (overwrites)
                        continue;
                    firstWrites.resize(slot + 1, std::array<float, 4>{-1e30f, 0, 0, 0});
                    firstWrites[slot] = b.clearColor;
                }
            }
        }
        BeginPass(list, targets, {}, rw, rh, false, toBackbuffer && !overwrites ? &clears : &firstWrites,
                  "pack pass", overwrites);
        if (!wholeTarget) {
            list.set_viewport({static_cast<float>(vx), static_cast<float>(vy), static_cast<float>(vw),
                               static_cast<float>(vh), 0.0f, 1.0f});
            list.set_scissor({static_cast<int32_t>(vx), static_cast<int32_t>(vy), vw, vh});
        }
        list.set_bind_group(0, gpu.UniformGroup(p->uniformChunk),
                            std::span<const uint32_t>(&p->uniformOffset, 1));
        list.set_bind_group(1, textures);
        BindStorage(list, *p);
        list.set_pipeline(pipe);
        list.set_vertex_buffer(0, quad);
        if (p->drawnPipeline == pipe) {
            list.draw(6, 1, 0, 0);
        } else {
            // Metal skips the draws of a pipeline that still compiles and counts them.
            const uint64_t pending = gpu.Dev().stats().pipelines_pending;
            list.draw(6, 1, 0, 0);
            if (gpu.Dev().stats().pipelines_pending == pending)
                p->drawnPipeline = pipe;
        }
        FinishPass(list);
        if (p->imageMask || !config.bufferObjects.empty())
            StorageBarrier(list, *p);
        if (trace)
            std::fprintf(stderr, "[jshader] pass %s %ux%u targets %zu\n", passName.c_str(), vw, vh,
                         targets.size());
        if (!toBackbuffer) {
            const std::map<int, bool> noOverrides;
            const auto& overrides = pc ? pc->flip : noOverrides;
            if (shadowPass) {
                const auto flips = PackFlipMask<2>(p->attachments, overrides);
                for (size_t i = 0; i < flips.size(); ++i)
                    if (flips[i] && shadowColorAlt[i]) {
                        std::swap(shadowColor[i], shadowColorAlt[i]);
                        shadowColorFlipped[i] = !shadowColorFlipped[i];
                    }
            } else {
                const auto flips = PackFlipMask<jshader::kMaxColorTex>(p->attachments, overrides);
                for (size_t i = 0; i < flips.size(); ++i)
                    if (flips[i])
                        FlipBuffer(i);
            }
        }
        return true;
    }

    void JavaPack::FlipBuffer(size_t index) {
        Buffer& b = bufs[index];
        if (!b.used || b.asImage)
            return;
        b.cur = 1 - b.cur;
        if (b.alternateUse == AlternateUse::None)
            b.alternateUse = AlternateUse::Visible;
    }

    bool JavaPack::RunChain(conduit::command_list& list, const char* base) {
        const bool shadowChain = jshader::ShadowComposite(base);
        // Virtual pre-passes perform explicit flips without executing a shader.
        if (const auto* pre = config.Find(std::string(base) + "_pre"))
            for (const auto& [index, flip] : pre->flip) {
                if (!flip || index < 0)
                    continue;
                if (shadowChain) {
                    if (index < 2 && shadowColorAlt[index]) {
                        std::swap(shadowColor[index], shadowColorAlt[index]);
                        shadowColorFlipped[index] = !shadowColorFlipped[index];
                    }
                } else if (index < jshader::kMaxColorTex) {
                    FlipBuffer(static_cast<size_t>(index));
                }
            }
        const uint32_t res = static_cast<uint32_t>(config.shadowMapResolution);
        for (const std::string& n : instance->PassChain(base)) {
            if (!instance->ProgramEnabled(n))
                continue;

            const std::shared_ptr<jshader::ProgramSource> src = instance->Program(n);
            if (src && !src->compute.empty() &&
                !RunCompute(list, n, shadowChain ? res : width, shadowChain ? res : height))
                return false;
            if (src && !src->fragment.ok) {
                lastError = n + ": " + src->fragment.error;
                return false;
            }
            if (!src || src->fragment.text.empty())
                continue;
            Output unused;
            if (!RunPass(list, n, false, unused))
                return false;
        }
        return true;
    }

    void JavaPack::CopyAttachment(conduit::command_list& list, conduit::texture_handle src,
                                  conduit::texture_handle dst) {
        const AttachmentCopy copy{src, dst};
        CopyAttachments(list, std::span(&copy, 1));
    }

    // Each group consists of independent surfaces. Transition the whole group
    // once so D3D12 and Vulkan can schedule the copies behind one barrier batch.
    void JavaPack::CopyAttachments(conduit::command_list& list, std::span<const AttachmentCopy> copies) {
        if (copies.empty())
            return;
        static thread_local std::vector<Gpu::TextureTransition> transitions;
        transitions.clear();
        for (auto [src, dst] : copies) {
            if (!src || !dst || src == dst)
                continue;
            transitions.push_back({src, conduit::state::copy_src});
            transitions.push_back({dst, conduit::state::copy_dst});
        }
        FinishPass(list);
        gpu.TransitionBatch(list, transitions);
        for (auto [src, dst] : copies) {
            if (!src || !dst || src == dst)
                continue;
            mipValidity.written(dst);
            conduit::texture_copy c{};
            const auto* sd = gpu.Dev().get_desc(src);
            c.width = sd ? sd->width : width;
            c.height = sd ? sd->height : height;
            list.copy_texture(dst, src, std::span<const conduit::texture_copy>(&c, 1));
        }
    }

    bool JavaPack::DepthToEngine(conduit::command_list& list, const Output& out) {
        if (!out.depth || !depth[0])
            return false;
        static const jshader::ExpandedSource vs = MakeSource(kFullscreenVertex),
                                             fs = MakeSource(kReverseDepthFragment);
        Program* p = GetProgram("builtin_reverse_depth", true, &vs, &fs);
        if (!p)
            return false;
        PipeState st;
        st.scene = false;
        // This built-in shader only exports depth. Keep the finished color
        // image out of the render pass on backends with depth-only pipelines.
        const bool depthOnly = PackDirectSampling(gpu.Api());
        if (!depthOnly) {
            st.colors[0] = out.colorFormat;
            st.colorCount = 1;
            st.mask = conduit::color_mask::none;
        }
        st.depth = conduit::format::d32_float;
        st.depthTest = true;
        st.depthWrite = true;
        st.depthOp = conduit::compare_op::always;
        const auto sampling = PackBaseDepthCopy(gpu.Api(), width, height, out.width, out.height)
                                  ? DepthSampling::BaseOnly
                                  : DepthSampling::Pack;
        const conduit::bind_group_handle textures = Textures(list, *p, {out.color, out.depth}, {}, sampling);
        const conduit::pipeline_handle pipe = PipelineFor(*p, st);
        if (!textures || !pipe)
            return false;
        jshader::PackDrawState d;
        const float mv[16] = {2, 0, 0, 0, 0, 2, 0, 0, 0, 0, 1, 0, -1, -1, 0, 1};
        std::memcpy(d.modelView, mv, sizeof(mv));
        d.viewHeight = static_cast<int>(out.height);
        if (!BindUniforms(list, *p, d, false))
            return false;
        const auto* target = gpu.Dev().get_desc(out.depth);
        const bool overwrite = depthOnly && target && target->width == out.width &&
                               target->height == out.height && target->samples == 1 &&
                               target->format == conduit::format::d32_float;
        if (depthOnly)
            BeginPass(list, {}, out.depth, out.width, out.height, false, nullptr, "pack depth", false,
                      overwrite ? DepthAccess::Overwrite : DepthAccess::Writable);
        else
            BeginPass(list, {out.color}, out.depth, out.width, out.height, false, nullptr, "pack depth");
        list.set_bind_group(0, gpu.UniformGroup(p->uniformChunk),
                            std::span<const uint32_t>(&p->uniformOffset, 1));
        list.set_bind_group(1, textures);
        BindStorage(list, *p);
        list.set_pipeline(pipe);
        list.set_vertex_buffer(0, quad);
        list.draw(6, 1, 0, 0);
        FinishPass(list);
        return true;
    }

    namespace {
        class CpuTimer {
        public:
            CpuTimer(double& sink, const bool& enabled)
                : sink(sink), enabled(enabled), start(std::chrono::steady_clock::now()) {}
            CpuTimer(const CpuTimer&) = delete;
            CpuTimer& operator=(const CpuTimer&) = delete;
            ~CpuTimer() {
                if (enabled)
                    sink +=
                        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start)
                            .count();
            }

        private:
            double& sink;
            const bool& enabled;
            std::chrono::steady_clock::time_point start;
        };

        const char* DebugTexture() {
            static const char* const debugTex = std::getenv("PERLIN_PACK_DEBUG_TEX");
            return debugTex;
        }
    }

    bool JavaPack::PrepareFrame(const FrameParams& params, const Output& out) {
        const float scale = std::clamp(out.scale, 0.25f, 1.0f);
        const uint32_t iw = std::max(1u, static_cast<uint32_t>(static_cast<float>(out.width) * scale));
        const uint32_t ih = std::max(1u, static_cast<uint32_t>(static_cast<float>(out.height) * scale));
        if (width != iw || height != ih || !depth[0]) {
            if (depth[0] && gpu.Api() != conduit::api::webgpu) {
                const bool overlap = PackDirectSampling(gpu.Api()) &&
                                     CanOverlapPackResize(gpu.Dev().query_memory_budget(),
                                                          uint64_t{width} * height, uint64_t{iw} * ih);
                if (!overlap)
                    gpu.Dev().wait_idle();
            }
            DestroyTargets();
            if (!CreateTargets(iw, ih)) {
                if (lastError.empty())
                    lastError = "could not create the shader pack's render targets";
                DestroyTargets();
                return false;
            }
        }
        frame = params;
        lightmapTex = out.lightmap;
        if (shadowSkipState < 0) {
            bool plain = config.images.empty() && config.bufferObjects.empty();
            for (const std::string& n : instance->PassChain("shadowcomp"))
                plain = plain && !instance->ProgramEnabled(n);
            shadowSkipState = plain ? 1 : 0;
        }
        ToGlDepth(params.handProjection, handProjection);
        for (int c = 0; c < 4; c++)
            handProjection[c * 4 + 2] *= 0.125f;
        ++frameStamp;
        frameUniformsReady = 0;
        // Only approved pipelines enter this cache, for this frame alone.
        recentPipelines.clear();

        if (static const bool stats = std::getenv("JSHADER_STATS") != nullptr; stats && frameStamp % 60 == 0)
            std::fprintf(stderr, "[jshader] frame %llu: %u passes, %u feedback copies\n",
                         static_cast<unsigned long long>(frameStamp), statPasses, statCopies);
        statPasses = statCopies = 0;
        return true;
    }

    bool JavaPack::SetupProgramsCompiled() {
        bool ready = true;
        for (const std::string& n : instance->PassChain("setup")) {
            if (!instance->ProgramEnabled(n))
                continue;
            const auto program = instance->Program(n);
            const size_t kernels = program ? program->compute.size() : 0;
            for (size_t i = 0; i < kernels; i++) {
                const bool compiled = GetCompute(n, i) != nullptr;
                if (!compiled)
                    ready = false;
            }
        }
        return ready;
    }

    bool JavaPack::RunSetupOnce(conduit::command_list& list) {
        if (setupDone)
            return true;
        if (!SetupProgramsCompiled())
            return false;
        for (const std::string& n : instance->PassChain("setup"))
            if (instance->ProgramEnabled(n) && !RunCompute(list, n, width, height))
                return false;
        setupDone = true;
        return true;
    }

    bool JavaPack::RecordScene(conduit::command_list& list, const Output& out) {
        GpuMark(list, "begin");
        if (!RunChain(list, "begin"))
            return false;
        GpuMark(list, "shadow");
        if (!shadowReuse) {
            DrawShadows(list);
            if (frameIncomplete) {
                shadowReuse = shadowCacheValid = false;
                tracker.ForgetShadow();
                return false;
            }
            if (config.shadowMipmap[0] && shadowDepth && !GeneratePackMips(list, shadowDepth))
                return false;
            if (config.shadowMipmap[1] && !sharedShadowSnapshot && shadowDepthNoTranslucents &&
                !GeneratePackMips(list, shadowDepthNoTranslucents))
                return false;
            if (config.shadowEnabled && shadowDepth && !RunChain(list, "shadowcomp"))
                return false;
        }
        GpuMark(list, "prepare");
        if (!RunChain(list, "prepare"))
            return false;
        GpuMark(list, "sky");
        skySunTex = out.sun;
        skyMoonTex = out.moon;
        skyEndTex = out.endSky;
        DrawSky(list);
        GpuMark(list, "terrain");
        DrawTerrain(list);
        if (frameIncomplete)
            return false;
        GpuMark(list, "entities+hand");
        using K = ExternalDraw::Kind;
        const auto particleOrder = config.particleOrder;
        DrawExternal(list,
                     {K::Entity, K::Eyes, K::Glowing, K::Lightning, K::Glint, K::Block, K::Cracks, K::Line},
                     false);
        if (!config.separateEntityDraws)
            DrawExternal(list, {K::EntityTranslucent, K::BlockTranslucent}, false);
        if (jshader::ParticleBefore(particleOrder, false))
            DrawExternal(list, {K::Particle}, false);
        if (jshader::ParticleBefore(particleOrder, true))
            DrawExternal(list, {K::ParticleTranslucent}, false);
        // Keep the previous mapping through early passes that read history.
        // Restore distinct handles before a hand can sample the new depthtex2.
        sharedDepthSnapshot = PackShareDepth(depthTexUsed[1], depthTexUsed[2],
                                             !externalByKind[static_cast<size_t>(K::Hand)].empty(),
                                             !externalByKind[static_cast<size_t>(K::HandGlint)].empty());
        if (depthTexUsed[2] && !sharedDepthSnapshot)
            CopyAttachment(list, depth[0], depth[2]);
        DrawExternal(list, {K::Hand, K::HandGlint}, false);
        // A hand shader may read last frame's depthtex1. Only publish the new
        // pre-hand snapshot after both batches have finished reading history.
        if (depthTexUsed[1] && depthTexUsed[2] && !sharedDepthSnapshot && PackDirectSampling(gpu.Api()) &&
            !PackHandWritesDepth(queued, externalByKind[static_cast<size_t>(K::Hand)]) &&
            !PackHandWritesDepth(queued, externalByKind[static_cast<size_t>(K::HandGlint)])) {
            std::swap(depth[1], depth[2]);
            sharedDepthSnapshot = true;
        } else if (depthTexUsed[1]) {
            CopyAttachment(list, depth[0], depth[1]);
        }
        if (DebugTexture()) {
            DrawTranslucent(list);
            return true;
        }
        GpuMark(list, "deferred");
        if (frameIncomplete || !RunChain(list, "deferred"))
            return false;
        GpuMark(list, "translucent");
        // Deferred passes paint the sky wherever nothing wrote depth, and mod meshes never do.
        DrawExternal(list, {K::ModMesh}, false);
        DrawTranslucent(list);
        if (config.separateEntityDraws)
            DrawExternal(list, {K::EntityTranslucent, K::BlockTranslucent}, false);
        if (!jshader::ParticleBefore(particleOrder, false))
            DrawExternal(list, {K::Particle}, false);
        if (!jshader::ParticleBefore(particleOrder, true))
            DrawExternal(list, {K::ParticleTranslucent}, false);
        DrawExternal(list, {K::Clouds, K::Weather}, false);
        DrawExternal(list, {K::HandTranslucent}, false);
        return !frameIncomplete && RunChain(list, "composite");
    }

    bool JavaPack::CopyColorToOutput(conduit::command_list& list, const Output& out, const char* debugTex) {
        static const jshader::ExpandedSource vs = MakeSource(kFullscreenVertex);
        static const jshader::ExpandedSource fs = [debugTex] {
            std::string copySrc = kCopyColorFragment;
            if (debugTex)
                for (size_t at = copySrc.find("colortex0"); at != std::string::npos;
                     at = copySrc.find("colortex0", at + 1))
                    copySrc.replace(at, 9, std::string("colortex") + debugTex);
            return MakeSource(copySrc.c_str());
        }();
        Program* p = GetProgram("builtin_copy_color", true, &vs, &fs);
        if (!p)
            return false;
        PipeState st;
        st.scene = false;
        st.colors[0] = out.colorFormat;
        st.colorCount = 1;
        const conduit::bind_group_handle textures = Textures(list, *p, {out.color});
        const conduit::pipeline_handle pipe = PipelineFor(*p, st);
        if (!textures || !pipe)
            return false;
        jshader::PackDrawState d;
        const float mv[16] = {2, 0, 0, 0, 0, 2, 0, 0, 0, 0, 1, 0, -1, -1, 0, 1};
        std::memcpy(d.modelView, mv, sizeof(mv));
        d.viewHeight = static_cast<int>(out.height);
        if (!BindUniforms(list, *p, d, false))
            return false;
        // Builtin copy writes every pixel. Reuse the uniform slice prepared above.
        BeginPass(list, {out.color}, {}, out.width, out.height, false, nullptr, "pack copy", true);
        list.set_bind_group(0, gpu.UniformGroup(p->uniformChunk),
                            std::span<const uint32_t>(&p->uniformOffset, 1));
        list.set_bind_group(1, textures);
        BindStorage(list, *p);
        list.set_pipeline(pipe);
        list.set_vertex_buffer(0, quad);
        list.draw(6, 1, 0, 0);
        FinishPass(list);
        return true;
    }

    bool JavaPack::Record(conduit::command_list& list, const FrameParams& params, const Output& out) {
        engineDepthReady = false;
        // Render attachments, copies and storage writes invalidate individual
        // chains. Unchanged history and reused shadows survive frame boundaries.
        mipValidity.beginFrame(resetPackHistory || params.teleported);
        lastError.clear();
        frameIncomplete = false;
        pipelinePending = false;
        if (!instance || !out.color || out.width == 0 || out.height == 0)
            return false;
        // A pending/failed compute pipeline cannot silently discard opaque terrain.
        if (terrainCull && !terrainCull->ReadyForDraw()) {
            meshes.Select(viewFrustum, params.cameraPosition[0], params.cameraPosition[1],
                          params.cameraPosition[2], terrainCullRadius, false, params.timeSeconds);
            GatherGeometry();
        }
        const CpuTimer cpuTimer(timing.cpuMs, timing.on);
        if (!PrepareFrame(params, out))
            return false;
        // Restore physical main/alternate identities before beginning a new frame.
        // On success persistent shadow data was copied back; on abort it is cleared.
        for (int i = 0; i < 2; ++i)
            if (shadowColorFlipped[i]) {
                std::swap(shadowColor[i], shadowColorAlt[i]);
                shadowColorFlipped[i] = false;
            }
        if (resetPackHistory || params.teleported)
            shadowCleared = false;
        GpuTimesBegin(list);
        GpuMark(list, "uniforms");
        resetPackHistory = resetPackHistory || params.teleported;
        if (resetPackHistory) {
            tracker.ForgetHistory();
            tracker.ForgetShadow();
            shadowReuse = shadowCacheValid = false;
        }
        BuildFrame(params, out);
        // Use the current shadow matrices and skip traversal for cached frames.
        GatherShadowGeometry(params.cameraPosition[0], params.cameraPosition[2]);
        BucketPackDraws(queued, externalByKind);
        GpuMark(list, "clears");
        ClearImages(list, false);
        for (Buffer& buffer : bufs) {
            buffer.cur = 0;
            buffer.alternateUse = AlternateUse::None;
        }
        ClearBuffers(list, params);
        resetPackHistory = false;
        const bool drawn = RunSetupOnce(list) && RecordScene(list, out);
        FinishPass(list);
        if (!drawn || frameIncomplete) {
            resetPackHistory = true;
            // An aborted compute/scene chain may have partially written persistent images.
            // Re-run setup from clean storage rather than reusing the partial frame.
            storageFresh = true;
            setupDone = false;
            shadowReuse = shadowCacheValid = false;
            tracker.ForgetShadow();
            GpuTimesEnd(list);
            return false;
        }

        GpuMark(list, "final");
        const char* debugTex = DebugTexture();
        // Never present packed G-buffer data as the final color when a declared final pass fails.
        const bool finished =
            !debugTex && instance->ProgramExists("final") && instance->ProgramEnabled("final")
                ? RunPass(list, "final", true, out)
                : CopyColorToOutput(list, out, debugTex);
        if (!finished || frameIncomplete) {
            resetPackHistory = true;
            // An aborted compute/scene chain may have partially written persistent images.
            // Re-run setup from clean storage rather than reusing the partial frame.
            storageFresh = true;
            setupDone = false;
            shadowReuse = shadowCacheValid = false;
            tracker.ForgetShadow();
            GpuTimesEnd(list);
            return false;
        }
        // The next frame starts with the last image in the main texture. The alternate needs the same
        // image too, unless its first use overwrites it.
        std::array<AttachmentCopy, jshader::kMaxColorTex + 2> history{};
        size_t count = 0;
        for (size_t i = 0; i < bufs.size(); ++i) {
            Buffer& b = bufs[i];
            if (!b.used || b.cur == 0 || config.color[i].clear)
                continue;
            if (b.alternateUse == AlternateUse::Overwritten && !config.color[i].mipmap) {
                std::swap(b.tex[0], b.tex[1]);
                b.cur = 0;
            } else {
                history[count++] = {b.tex[1], b.tex[0]};
            }
        }
        for (int i = 0; i < 2; ++i)
            if (shadowColorFlipped[i] && !config.shadowColorClear[i])
                history[count++] = {shadowColor[i], shadowColorAlt[i]};
        CopyAttachments(list, std::span(history.data(), count));
        GpuMark(list, "depth to engine");
        engineDepthReady = DepthToEngine(list, out);
        ++completedFrames;
        GpuTimesEnd(list);
        return true;
    }

    void JavaPack::GpuTimesBegin(conduit::command_list& list) {
        static const bool on = std::getenv("JSHADER_GPU_TIMES") != nullptr;
        timing.on = on && gpu.Caps().features.timestamp_queries;
        if (!timing.on)
            return;
        const uint32_t slots = std::max(1u, gpu.Frames());
        if (!timing.queries) {
            conduit::query_set_desc qd;
            qd.count = kTimerMarks * slots;
            qd.name = "pack gpu times";
            timing.queries = gpu.Dev().create_query_set(qd);
            timing.readback.assign(slots, {});
            timing.names.assign(slots, {});
            for (auto& b : timing.readback) {
                conduit::buffer_desc bd;
                bd.size = kTimerMarks * sizeof(uint64_t);
                bd.usage = conduit::buffer_usage::copy_dst;
                bd.memory = conduit::memory_class::readback;
                bd.name = "pack gpu times";
                b = gpu.Dev().create_buffer(bd);
            }
            if (!timing.queries) {
                timing.on = false;
                return;
            }
        }
        timing.slot = gpu.FrameSlot() % slots;

        std::vector<std::string>& names = timing.names[timing.slot];
        if (names.size() >= 2) {
            if (const uint8_t* data = gpu.Dev().map(timing.readback[timing.slot])) {
                const uint64_t* t = reinterpret_cast<const uint64_t*>(data);
                const double ns = gpu.Dev().timestamp_period_ns();
                for (size_t i = 0; i + 1 < names.size(); i++)
                    if (t[i + 1] >= t[i])
                        timing.sum[names[i]] += static_cast<double>(t[i + 1] - t[i]) * ns * 1e-6;
                timing.frames++;
            }
        }
        static const int every = [] {
            const char* v = std::getenv("JSHADER_GPU_TIMES");
            return v && std::atoi(v) > 1 ? std::atoi(v) : 120;
        }();
        if (timing.frames >= every) {
            std::vector<std::pair<double, std::string>> rows;
            double total = 0;
            for (const auto& [n, ms] : timing.sum) {
                rows.emplace_back(ms / timing.frames, n);
                total += ms / timing.frames;
            }
            std::sort(rows.rbegin(), rows.rend());
            std::string line = "gpu ms per frame: total " + std::to_string(total).substr(0, 5) +
                               " (cpu recording " +
                               std::to_string(timing.cpuMs / timing.frames).substr(0, 5) + " ms)";
            timing.cpuMs = 0;
            for (const auto& [ms, n] : rows)
                line += ", " + n + " " + std::to_string(ms).substr(0, 5);
            Log("jshader", "{}", line.c_str());
            std::vector<std::pair<double, std::string>> cpuRows;
            for (const auto& [n, ms] : timing.cpuSum)
                cpuRows.emplace_back(ms / timing.frames, n);
            std::sort(cpuRows.rbegin(), cpuRows.rend());
            std::string cpuLine = "cpu ms per frame:";
            for (const auto& [ms, n] : cpuRows)
                cpuLine += " " + n + " " + std::to_string(ms).substr(0, 5) + ",";
            Log("jshader", "{}", cpuLine.c_str());
            timing.cpuSum.clear();
            timing.sum.clear();
            timing.frames = 0;
        }
        names.clear();
        GpuMark(list, "start");
    }

    void JavaPack::GpuMark(conduit::command_list& list, const std::string& name) {
        if (!timing.on)
            return;
        std::vector<std::string>& names = timing.names[timing.slot];
        if (names.size() + 1 >= kTimerMarks)
            return;
        FinishPass(list);
        list.write_timestamp(timing.queries, timing.slot * kTimerMarks + static_cast<uint32_t>(names.size()));
        const auto now = std::chrono::steady_clock::now();
        if (!names.empty())
            timing.cpuSum[names.back()] +=
                std::chrono::duration<double, std::milli>(now - timing.cpuLast).count();
        timing.cpuLast = now;
        names.push_back(name);
    }

    void JavaPack::GpuTimesEnd(conduit::command_list& list) {
        if (!timing.on)
            return;
        GpuMark(list, "end");
        std::vector<std::string>& names = timing.names[timing.slot];
        list.resolve_queries(timing.queries, timing.slot * kTimerMarks, static_cast<uint32_t>(names.size()),
                             timing.readback[timing.slot], 0);
    }

}
