#include "client/systems/renderer/gpu/pack/ProgramResources.hpp"
#include "client/systems/renderer/gpu/pack/FeedbackPoolPlan.hpp"
#include "client/systems/renderer/gpu/pack/PackTargetPolicy.hpp"
#include "client/systems/renderer/gpu/pack/PackShadowPolicy.hpp"
#include "client/systems/renderer/gpu/pack/PackFrameWork.hpp"
#include "client/systems/renderer/gpu/pack/PackEntityPolicy.hpp"
#include "client/systems/renderer/gpu/pack/JavaPack.hpp"
#include "client/systems/renderer/gpu/pack/ProgramHelpers.hpp"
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

namespace perlin::gpu {
    using namespace pack_detail;
    namespace {

        conduit::format ImageFormat(const std::string& internal, bool& integer) {
            static const std::map<std::string, std::pair<conduit::format, bool>> formats = {
                {"rgba8", {conduit::format::rgba8_unorm, false}},
                {"rgba", {conduit::format::rgba8_unorm, false}},
                {"rgb8", {conduit::format::rgba8_unorm, false}},
                {"rg8", {conduit::format::rg8_unorm, false}},
                {"r8", {conduit::format::r8_unorm, false}},
                {"rgba16f", {conduit::format::rgba16_float, false}},
                {"rgb16f", {conduit::format::rgba16_float, false}},
                {"rg16f", {conduit::format::rg16_float, false}},
                {"r16f", {conduit::format::r16_float, false}},
                {"rgba32f", {conduit::format::rgba32_float, false}},
                {"rgb32f", {conduit::format::rgba32_float, false}},
                {"rg32f", {conduit::format::rg32_float, false}},
                {"r32f", {conduit::format::r32_float, false}},
                {"rgba16", {conduit::format::rgba16_unorm, false}},
                {"rg16", {conduit::format::rg16_unorm, false}},
                {"rgb10_a2", {conduit::format::rgb10a2_unorm, false}},
                {"r11f_g11f_b10f", {conduit::format::r11g11b10_float, false}},
                {"r8ui", {conduit::format::r8_uint, true}},
                {"r16ui", {conduit::format::r16_uint, true}},
                {"r32ui", {conduit::format::r32_uint, true}},
                {"rg32ui", {conduit::format::rg32_uint, true}},
                {"rgba32ui", {conduit::format::rgba32_uint, true}},
                {"r32i", {conduit::format::r32_uint, true}},
                {"rgba32i", {conduit::format::rgba32_uint, true}},
                {"rg32i", {conduit::format::rg32_uint, true}},
                {"r16i", {conduit::format::r16_uint, true}},
                {"r8i", {conduit::format::r8_uint, true}}};
            const auto it = formats.find(jshader::ImageFormatQualifier(internal));
            if (it == formats.end()) {
                integer = false;
                return conduit::format::unknown;
            }
            integer = it->second.second;
            return it->second.first;
        }

    }
    namespace pack_detail {
        std::string TextureStageOf(const std::string& program) {
            const auto starts = [&](const char* p) {
                return program.starts_with(p);
            };
            if (starts("shadowcomp"))
                return "shadowcomp";
            if (starts("gbuffers") || starts("shadow") || starts("dh_"))
                return "gbuffers";
            if (starts("deferred"))
                return "deferred";
            if (starts("composite") || starts("final"))
                return "composite";
            if (starts("prepare"))
                return "prepare";
            if (starts("begin"))
                return "begin";
            if (starts("setup"))
                return "setup";
            return "composite";
        }

    }
    void JavaPack::Pool::Start(int n) {
        workers = std::make_unique<Workers>();
        for (int i = 0; i < std::max(1, n); i++)
            workers->threads.emplace_back([started = workers.get()] {
                started->Loop();
            });
    }

    void JavaPack::Pool::DropWaitingJobs() {
        std::deque<std::function<void()>> dropped;
        std::lock_guard<std::mutex> lock(workers->m);
        dropped.swap(workers->jobs);
    }

    JavaPack::Pool::Workers::~Workers() {
        {
            std::lock_guard<std::mutex> lock(m);
            quit = true;
        }
        cv.notify_all();
        for (auto& t : threads)
            t.join();
    }

    std::shared_future<std::shared_ptr<JavaPack::Converted>>
    JavaPack::Pool::Submit(std::function<std::shared_ptr<Converted>()> fn) {
        auto task = std::make_shared<std::packaged_task<std::shared_ptr<Converted>()>>(std::move(fn));
        auto fut = task->get_future().share();
        {
            std::lock_guard<std::mutex> lock(workers->m);
            workers->jobs.emplace_back([task] {
                (*task)();
            });
        }
        workers->cv.notify_one();
        return fut;
    }

    void JavaPack::Pool::Workers::Loop() {
        LowerThreadPriority();
        for (;;) {
            std::function<void()> job;
            {
                std::unique_lock<std::mutex> lock(m);
                cv.wait(lock, [this] {
                    return quit || !jobs.empty();
                });
                if (quit)
                    return;
                job = std::move(jobs.front());
                jobs.pop_front();
            }
            job();
        }
    }

    size_t JavaPack::PackSetHash::operator()(const PackSet& s) const {
        uint64_t h = 1469598103934665603ull;
        for (size_t i = 0; i < s.texture.size(); i++) {
            h = (h ^ s.texture[i].value) * 1099511628211ull;
            h = (h ^ s.sampler[i]) * 1099511628211ull;
            h = (h ^ static_cast<uint64_t>(s.dim[i])) * 1099511628211ull;
        }
        if constexpr (sizeof(size_t) == 4)
            h ^= h >> 32;
        return static_cast<size_t>(h);
    }

    JavaPack::JavaPack(Gpu& g, ChunkMeshStore& store) : gpu(g), meshes(store) {
        trace = std::getenv("JSHADER_TRACE") != nullptr;
    }

    JavaPack::~JavaPack() {
        pool.Stop();
        if (!handedOver)
            ReleaseAll();
    }

    void JavaPack::DestroyPrograms() {
        conduit::device& dev = gpu.Dev();
        if (timing.queries)
            dev.destroy(timing.queries);
        for (conduit::buffer_handle b : timing.readback)
            if (b)
                dev.destroy(b);
        timing = {};
        for (auto& kv : programs) {
            if (kv.second->vs)
                dev.destroy(kv.second->vs);
            if (kv.second->fs)
                dev.destroy(kv.second->fs);
            if (kv.second->gs)
                dev.destroy(kv.second->gs);
            if (kv.second->tc)
                dev.destroy(kv.second->tc);
            if (kv.second->te)
                dev.destroy(kv.second->te);
            if (kv.second->cs)
                dev.destroy(kv.second->cs);
            if (kv.second->computePipeline)
                dev.destroy(kv.second->computePipeline);
        }
        programs.clear();
        for (auto& kv : pipelines)
            if (kv.second)
                dev.destroy(kv.second);
        pipelines.clear();
        recentPipelines.clear();
    }

    void JavaPack::DestroyStatic() {
        for (conduit::texture_handle t : owned)
            gpu.DestroyTexture(t);
        owned.clear();
        staticTextures.clear();
        white = flatNormal = blackTex = noise = {};
        customTextures.clear();
        customTypedKeys.clear();
        customAtlasKeys.clear();
    }

    void JavaPack::ReleaseAll() {
        conduit::device& dev = gpu.Dev();
        if (gpu.Api() != conduit::api::webgpu)
            dev.wait_idle();
        DestroyTargets();
        DestroyPrograms();
        for (conduit::sampler_handle& s : samplers)
            if (s) {
                dev.destroy(s);
                s = {};
            }
        if (pipelineLayout)
            dev.destroy(pipelineLayout);
        if (textureLayout)
            dev.destroy(textureLayout);
        if (imageLayout)
            dev.destroy(imageLayout);
        if (bufferLayout)
            dev.destroy(bufferLayout);
        pipelineLayout = {};
        textureLayout = imageLayout = bufferLayout = {};
        if (skyStatic) {
            gpu.ForgetBuffer(skyStatic);
            dev.destroy(skyStatic);
            skyStatic = {};
        }
        if (quad) {
            gpu.ForgetBuffer(quad);
            dev.destroy(quad);
            quad = {};
        }
        DestroyStatic();
        if (atlas)
            gpu.DestroyTexture(atlas);
        atlas = {};
    }

    conduit::texture_handle JavaPack::MakeTexture(uint32_t w, uint32_t h, conduit::format format,
                                                  conduit::texture_usage usage, const char* texName,
                                                  uint32_t mips) {
        if (gpu.Api() == conduit::api::webgpu &&
            (w > gpu.Caps().limits.max_texture2d || h > gpu.Caps().limits.max_texture2d)) {
            lastError = "shader pack texture exceeds WebGPU dimension limit";
            return {};
        }
        conduit::texture_desc td;
        td.format = format;
        td.width = std::max(1u, w);
        td.height = std::max(1u, h);
        td.usage = usage;
        td.mips = mips;
        td.name = texName;
        const conduit::texture_handle t = gpu.Dev().create_texture(td);
        if (t) {
            gpu.SetState(t, conduit::state::undefined);
            owned.push_back(t);
        }
        return t;
    }

    conduit::sampler_handle JavaPack::SamplerFor(int id) {
        conduit::sampler_handle& slot = samplers[static_cast<size_t>(id)];
        if (slot)
            return slot;
        conduit::sampler_desc sd;
        sd.max_anisotropy = 1.0f;
        const auto point = [&] {
            sd.min = sd.mag = conduit::filter::nearest;
        };
        switch (id) {
        case SPointClamp:
            point();
            sd.mip = conduit::filter::nearest;
            break;
        case SLinearClamp:
            break;
        case SLinearBaseClamp:
            sd.max_lod = 0.0f;
            break;
        case SPointBaseClamp:
            point();
            sd.mip = conduit::filter::nearest;
            sd.max_lod = 0.0f;
            break;
        case SLinearRepeat:
            sd.u = sd.v = sd.w = conduit::address_mode::repeat;
            break;
        case SPointRepeat:
            point();
            sd.mip = conduit::filter::nearest;
            sd.u = sd.v = sd.w = conduit::address_mode::repeat;
            break;
        case SAtlas:
            point();
            sd.u = sd.v = sd.w = conduit::address_mode::repeat;
            break;
        case SCompareLinear:
            sd.compare = true;
            sd.compare_op = conduit::compare_op::less_equal;
            sd.mip = conduit::filter::nearest;
            break;
        case SComparePoint:
            point();
            sd.mip = conduit::filter::nearest;
            sd.compare = true;
            sd.compare_op = conduit::compare_op::less_equal;
            break;
        }
        slot = gpu.Dev().create_sampler(sd);
        return slot;
    }

    bool JavaPack::CreateLayouts() {
        conduit::device& dev = gpu.Dev();
        std::vector<conduit::bind_layout_entry> entries;
        for (uint32_t s = 0; s < kTextureSlots; s++) {
            entries.push_back({s * 2, conduit::binding_type::sampled_texture,
                               conduit::shader_stage::fragment | conduit::shader_stage::vertex, 1,
                               conduit::texture_dim::tex2d, true});
            entries.push_back({s * 2 + 1, conduit::binding_type::sampler,
                               conduit::shader_stage::fragment | conduit::shader_stage::vertex, 1,
                               conduit::texture_dim::tex2d, true});
        }
        for (auto& e : entries)
            e.stages = conduit::shader_stage::all;
        conduit::bind_layout_desc bl;
        bl.entries = entries;
        bl.name = "java pack textures";
        textureLayout = dev.create_bind_layout(bl);

        std::vector<conduit::bind_layout_entry> imageEntries, bufferEntries;
        for (uint32_t i = 0; i < kImageSlots; i++)
            imageEntries.push_back({i, conduit::binding_type::storage_texture_rw, conduit::shader_stage::all,
                                    1, conduit::texture_dim::tex2d, false});
        for (uint32_t i = 0; i < kSsboSlots; i++)
            bufferEntries.push_back({i, conduit::binding_type::storage_buffer_rw, conduit::shader_stage::all,
                                     1, conduit::texture_dim::tex2d, false});
        bl.entries = imageEntries;
        bl.name = "java pack images";
        imageLayout = dev.create_bind_layout(bl);
        bl.entries = bufferEntries;
        bl.name = "java pack buffers";
        bufferLayout = dev.create_bind_layout(bl);
        conduit::pipeline_layout_desc pl;
        pl.sets[0] = gpu.UniformLayout();
        pl.sets[1] = textureLayout;
        if (gpu.Api() != conduit::api::webgpu) {
            pl.sets[2] = imageLayout;
            pl.sets[3] = bufferLayout;
        }
        pl.name = "java pack";
        pipelineLayout = dev.create_pipeline_layout(pl);

        const QuadVertex verts[6] = {{0, 0, 0, 0, 0}, {1, 0, 0, 1, 0}, {1, 1, 0, 1, 1},
                                     {0, 0, 0, 0, 0}, {1, 1, 0, 1, 1}, {0, 1, 0, 0, 1}};
        quad = gpu.CreateStatic(verts, sizeof(verts), conduit::buffer_usage::vertex, "java pack quad");
        return textureLayout && imageLayout && bufferLayout && pipelineLayout && quad;
    }

    std::vector<std::string> JavaPack::ExtraFeatures() const {

        const conduit::api api = gpu.Api();
        std::vector<std::string> features;
        if (api == conduit::api::vulkan || api == conduit::api::d3d12 || api == conduit::api::metal)
            features = {"CUSTOM_IMAGES", "COMPUTE_SHADERS", "SSBO"};
        if ((api == conduit::api::vulkan || (api == conduit::api::gles || api == conduit::api::opengl) ||
             api == conduit::api::d3d12 || api == conduit::api::d3d11) &&
            gpu.Caps().features.tessellation_shaders && gpu.Caps().limits.max_patch_control_points >= 3 &&
            !std::getenv("JSHADER_FORCE_HLSL") && !std::getenv("JSHADER_VIA_HLSL"))
            features.emplace_back("TESSELLATION_SHADERS");
        return features;
    }

    namespace {
        const char* VendorName(uint32_t vendorId, const std::string& adapterName) {
            switch (vendorId) {
            case 0x10DE:
                return "NVIDIA Corporation";
            case 0x1002:
                return "AMD";
            case 0x8086:
                return "Intel";
            case 0x106B:
                return "Apple";
            default:
                return adapterName.c_str();
            }
        }

        bool SupportedBackend(conduit::api api) {
            return api == conduit::api::vulkan || api == conduit::api::d3d12 || api == conduit::api::d3d11 ||
                   api == conduit::api::metal || (api == conduit::api::gles || api == conduit::api::opengl) ||
                   (api == conduit::api::webgpu && jshader::WebGpuTranslatorAvailable());
        }

        int WorkerCount() {
            return static_cast<int>(
                WorkerOverride(std::getenv("PERLIN_SHADER_THREADS"), DefaultRenderWorkers().assets, 1, 16));
        }

        class LoadTimer {
        public:
            void Lap(const char* what) const {
                if (!enabled)
                    return;
                const auto elapsed = std::chrono::steady_clock::now() - start;
                std::fprintf(stderr, "[jshader] load %s: %lld ms\n", what,
                             static_cast<long long>(
                                 std::chrono::duration_cast<std::chrono::milliseconds>(elapsed).count()));
            }

        private:
            std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
            bool enabled = std::getenv("JSHADER_TRACE") != nullptr;
        };
    }

    bool JavaPack::Fail(std::string& error, std::string message) {
        error = std::move(message);
        lastError = error;
        return false;
    }

    void JavaPack::UseWorld(const Config& cfg) {
        path = cfg.path;
        blockName = cfg.blockName;
        blockEmission = cfg.blockEmission;
        noSkyLight = cfg.dimension != "world0";
    }

    bool JavaPack::OpenInstance(const Config& cfg, std::string& error) {
        auto source = jshader::OpenPack(cfg.path);
        if (!source)
            return Fail(error, "could not open shader pack '" + cfg.path + "'");
        jshader::EngineEnvironment env;
        const conduit::adapter_info& adapter = gpu.Dev().caps().adapter;
        env.renderer = adapter.name;
        env.vendor = VendorName(adapter.vendor_id, adapter.name);
        env.features = jshader::BaseFeatureFlags();
        for (const std::string& f : ExtraFeatures())
            env.features.insert(f);
        instance = std::make_shared<jshader::ShaderPackInstance>(
            std::shared_ptr<jshader::PackSource>(std::move(source)), cfg.options,
            jshader::EngineMacros(260300, false, env));
        if (!instance->MissingFeatures().empty())
            return Fail(error, instance->FirstError());
        return true;
    }

    void JavaPack::ResetShadowState(const Config& cfg) {
        bool programmable = false;
        for (const auto& info : jshader::StandardPrograms()) {
            if (!std::string_view(info.name).starts_with("shadow") || !instance->ProgramEnabled(info.name))
                continue;
            const auto program = instance->Program(info.name);
            if (program && (!program->geometry.text.empty() || !program->geometry.ok ||
                            program->HasTessellation() || !program->compute.empty())) {
                programmable = true;
                break;
            }
        }
        for (const auto& pass : instance->PassChain("shadowcomp"))
            programmable = programmable || instance->ProgramEnabled(pass);
        const auto policy = ChoosePackShadowPolicy(config.shadowMapResolution, cfg.shadowResolutionLimit,
                                                   cfg.shadowInterval, cfg.shadowCache, programmable);
        shadowProgrammable = policy.programmable;
        shadowResPatch = 0;
        shadowInterval = policy.interval;
        shadowSkipState = programmable ? 0 : -1;
        prepassState = -1;
        tracker.ForgetShadow();
        shadowReuse = false;
        shadowCacheOn = policy.cache;
        shadowPartial = shadowCacheValid = false;
        if (programmable) {
            Log("jshader", "programmable shadow map: preserving {}x{}, rebuilding every frame",
                policy.resolution, policy.resolution);
        } else if (policy.resolution != config.shadowMapResolution) {
            Log("jshader", "shadow map {} capped to {} for this gpu and shadow quality",
                config.shadowMapResolution, policy.resolution);
            config.shadowMapResolution = policy.resolution;
            shadowResPatch = policy.resolution;
        }
    }

    bool JavaPack::EnsurePlaceholderImage(const std::string& name, const std::string& type,
                                          const std::string& format) {
        if (imageSlotOf.contains(name))
            return true;
        if (images.size() >= kImageSlots)
            return false;
        Image img;
        img.info.name = name;
        img.info.clear = true;
        img.info.relative = false;
        img.info.dims = type.contains("3D") ? 3 : 2;
        img.info.width = img.info.height = img.info.depth = 1;
        std::string internal = format;
        if (internal.empty())
            internal = type.starts_with("uimage") ? "r32ui" : type.starts_with("iimage") ? "r32i" : "rgba16f";
        img.info.internalFormat = internal;
        img.format = ImageFormat(internal, img.integer);
        if (img.format == conduit::format::unknown)
            img.format = ImageFormat(type.starts_with("uimage")   ? "r32ui"
                                     : type.starts_with("iimage") ? "r32i"
                                                                  : "rgba16f",
                                     img.integer);
        img.dim = img.info.dims == 3 ? conduit::texture_dim::tex3d : conduit::texture_dim::tex2d;
        conduit::texture_desc td;
        td.dim = img.dim;
        td.format = img.format;
        td.width = td.height = 1;
        td.depth_or_layers = 1;
        td.usage = conduit::texture_usage::sampled | conduit::texture_usage::storage |
                   conduit::texture_usage::copy_dst | conduit::texture_usage::copy_src;
        td.name = name.c_str();
        img.tex = gpu.Dev().create_texture(td);
        if (!img.tex)
            return false;
        gpu.SetState(img.tex, conduit::state::undefined);
        owned.push_back(img.tex);
        Log("jshader",
            "image {} is used by the pack but not declared for these settings; using a 1x1 placeholder",
            name.c_str());
        imageSlotOf[name] = static_cast<int>(images.size());
        images.push_back(std::move(img));
        return true;
    }

    void JavaPack::PlaceholdersForUndeclaredImages(const std::string& text) {
        for (const jshader::glsl::ImageDecl& decl : jshader::glsl::FindImageDeclarations(text)) {
            if (imageSlotOf.contains(decl.name))
                continue;
            std::string format = decl.layoutFirst;
            if (format == "binding" || format == "set" || format == "location")
                format.clear();
            EnsurePlaceholderImage(decl.name, decl.type, format);
        }
    }

    void JavaPack::RegisterConfiguredImages() {
        images.clear();
        imageSlotOf.clear();
        imageSamplerOf.clear();
        for (const jshader::CustomImage& info : config.images) {
            Image img;
            img.info = info;
            {
                const std::string q = jshader::ImageFormatQualifier(info.internalFormat);
                if (q == "rgba16i" || q == "rgba8i")
                    img.info.internalFormat = "rgba32i";
                else if (q == "rgba16ui" || q == "rgba8ui")
                    img.info.internalFormat = "rgba32ui";
                else if (q == "rg16i" || q == "rg8i")
                    img.info.internalFormat = "rg32i";
                else if (q == "rg16ui" || q == "rg8ui")
                    img.info.internalFormat = "rg32ui";
            }
            img.format = ImageFormat(img.info.internalFormat, img.integer);
            img.dim = info.dims == 3 ? conduit::texture_dim::tex3d : conduit::texture_dim::tex2d;
            if (img.format == conduit::format::unknown || info.dims == 1) {
                Log("jshader", "image {}: format {} / {}D is not supported", info.name.c_str(),
                    info.internalFormat.c_str(), info.dims);
                continue;
            }
            const int slot = static_cast<int>(images.size());
            imageSlotOf[info.name] = slot;
            if (!info.sampler.empty())
                imageSamplerOf[info.sampler] = slot;
            images.push_back(std::move(img));
        }
    }

    bool JavaPack::ReadPack(const Config& cfg, std::string& error) {
        alphaCache.clear();
        const conduit::api api = gpu.Api();
        if (!SupportedBackend(api))
            return Fail(
                error,
                std::string(
                    "Java shader packs need the Vulkan, Direct3D 12, Direct3D 11, Metal, OpenGL ES or browser WebGPU (with shader translator) "
                    "renderer (this one is ") +
                    conduit::api_name(api) + ")");
        const LoadTimer timer;
        if (!OpenInstance(cfg, error))
            return false;
        timer.Lap("opened");
        instance->SetDimension(cfg.dimension);
        name = instance->Name().empty() ? cfg.path : instance->Name();
        config = jshader::ParsePipelineConfig(*instance);
        bool deferred = false;
        for (const auto& pass : instance->PassChain("deferred"))
            deferred |= instance->ProgramEnabled(pass);
        config.particleOrder = jshader::EffectiveParticleOrder(config.particleOrder, deferred);
        stageTextureOverridesRetired.clear();
        std::array<bool, jshader::kMaxColorTex> alternates{};
        const std::array<int, 1> defaultTargets{0};
        const std::map<int, bool> defaultFlips;
        for (const char* stage : {"begin", "shadowcomp", "prepare", "deferred", "composite"}) {
            std::array<bool, jshader::kMaxColorTex> retired{};
            for (const std::string& pass : instance->PassChain(stage)) {
                if (!instance->ProgramEnabled(pass))
                    continue;
                stageTextureOverridesRetired.emplace(pass, retired);
                const auto source = instance->Program(pass);
                if (!source || source->fragment.text.empty() || jshader::ShadowComposite(pass))
                    continue;
                const auto* pc = config.Find(pass);
                const auto& flips = pc ? pc->flip : defaultFlips;
                const std::span<const int> targets = source->hasDrawBuffersTag
                                                         ? std::span<const int>(source->drawBuffers)
                                                         : std::span<const int>(defaultTargets);
                PlanPackAlternates(alternates, targets, flips);
                PackFlipMask<jshader::kMaxColorTex>(targets, flips, &retired);
            }
            if (std::string_view(stage) == "composite")
                stageTextureOverridesRetired.emplace("final", retired);
        }
        for (const auto& [name, program] : config.programs)
            PlanPackAlternates(alternates, std::span<const int>{}, program.flip);
        for (size_t i = 0; i < alternates.size(); ++i)
            bufs[i].needsAlternate = alternates[i];
        shadowCompositeTargets = false;
        for (const auto& n : instance->PassChain("shadowcomp")) {
            if (!instance->ProgramEnabled(n))
                continue;
            const auto program = instance->Program(n);
            shadowCompositeTargets |= program && !program->fragment.text.empty();
        }
        if (const auto* pre = config.Find("shadowcomp_pre"))
            shadowCompositeTargets |= !pre->flip.empty();
        // Custom images and SSBOs elsewhere in the pack (BSL's and Complementary's lighting and
        // voxel passes) do not matter here: GPU culling only changes which main-view terrain
        // draws run, with the same bindings as the CPU path. The terrain programs themselves are
        // rejected below if they write images, use atomics or declare a storage buffer.
        gpuTerrainEligible =
            config.frustumCulling && instance->GetDirectives().Number("countInstances", 1) == 1;
        for (const char* n : {"gbuffers_terrain_solid", "gbuffers_terrain_cutout"}) {
            const auto program = instance->Program(n);
            if (!program || !program->found || program->HasTessellation() ||
                !program->geometry.text.empty() || !program->compute.empty() ||
                !jshader::DrawPartitionIndependent(program->vertex.text) ||
                !jshader::DrawPartitionIndependent(program->fragment.text))
                gpuTerrainEligible = false;
        }
        Log("javapack", "gpu terrain culling {}",
            gpuTerrainEligible ? "eligible" : "not eligible (CPU culling)");
        ResetShadowState(cfg);
        timer.Lap("parsed config");

        if (config.images.size() > kImageSlots)
            return Fail(error, "shader pack exceeds the supported custom image slot count");
        RegisterConfiguredImages();
        setupDone = false;
        for (const std::string& problem : custom.Load(config.customUniformProps))
            Log("jshader", "custom uniform: {}", problem.c_str());
        table.SetCustom(&custom);
        if (api == conduit::api::webgpu) {
            // Keep the translator off the presentation thread, limit its memory
            // footprint and reject unsupported stages before switching renderers.
            if (!config.images.empty() || !config.bufferObjects.empty())
                return Fail(error, "WebGPU Java shaders do not support custom images or SSBOs yet");
            for (const auto& tex : config.textures)
                if (tex.sampler.starts_with("depthtex") || tex.sampler.starts_with("shadowtex") ||
                    tex.sampler == "gdepthtex" || tex.sampler == "shadow" || tex.sampler == "watershadow")
                    return Fail(
                        error, "WebGPU Java shaders cannot override depth samplers with custom textures yet");
            for (const std::string& program : UsageProgramNames()) {
                if (!instance->ProgramExists(program) || !instance->ProgramEnabled(program))
                    continue;
                const auto src = instance->Program(program);
                if (src && (!src->compute.empty() || !src->geometry.text.empty()))
                    return Fail(error,
                                program + ": WebGPU Java shaders do not support compute/geometry stages yet");
            }
            for (const std::string& program : instance->PassChain("setup"))
                if (instance->ProgramEnabled(program))
                    return Fail(error, "WebGPU Java shader setup stages are not supported yet");
        }
        ScanUsage();
        if (api == conduit::api::webgpu && !images.empty())
            return Fail(error, "WebGPU Java shaders do not support storage images yet");
        timer.Lap("scanned");
        return true;
    }

    bool JavaPack::Load(const Config& cfg, std::string& error) {
        UseWorld(cfg);
        if (!ReadPack(cfg, error))
            return false;
        const LoadTimer timer;
        separateAo = config.separateAo;
        oldLighting = config.oldLighting;
        pool.Start(gpu.Api() == conduit::api::webgpu ? std::min(2, WorkerCount()) : WorkerCount());
        if (!CreateLayouts())
            return Fail(error, "could not create the shader pack's bind layouts");
        timer.Lap("layouts");
        CreateStatic();
        staticFiles = {config.noiseTextureResolution, config.noiseTexture, config.textures};
        timer.Lap("static");
        BuildBlockMap();
        timer.Lap("blocks");
        return true;
    }

    void JavaPack::LoadDimension(const Config& cfg, JavaPack& previous) {
        previous.pool.DropWaitingJobs();
        if (previous.loading.valid())
            previous.loading.wait();
        if (gpu.Api() != conduit::api::webgpu) {
            const uint64_t pixels = uint64_t{previous.width} * previous.height;
            if (!PackDirectSampling(gpu.Api()) ||
                !CanOverlapPackResize(gpu.Dev().query_memory_budget(), pixels, pixels))
                gpu.Dev().wait_idle();
        }
        previous.DestroyTargets();
        previous.DestroyPrograms();
        previous.handedOver = true;

        UseWorld(cfg);
        previousInstance = previous.Instance();
        separateAo = previous.separateAo;
        oldLighting = previous.oldLighting;
        pool = std::move(previous.pool);

        textureLayout = previous.textureLayout;
        imageLayout = previous.imageLayout;
        bufferLayout = previous.bufferLayout;
        pipelineLayout = previous.pipelineLayout;
        samplers = previous.samplers;
        quad = previous.quad;
        skyStatic = previous.skyStatic;
        starVertexCount = previous.starVertexCount;

        // Without its targets a pack owns only its static textures.
        owned = std::move(previous.owned);
        staticFiles = std::move(previous.staticFiles);
        staticTextures = std::move(previous.staticTextures);
        white = previous.white;
        flatNormal = previous.flatNormal;
        blackTex = previous.blackTex;
        noise = previous.noise;
        noiseSampler = previous.noiseSampler;
        customTextures = std::move(previous.customTextures);
        customTypedKeys = std::move(previous.customTypedKeys);
        customAtlasKeys = std::move(previous.customAtlasKeys);

        atlas = previous.atlas;
        atlasTilePx = previous.atlasTilePx;
        atlasTiles = previous.atlasTiles;
        atlasCapacity = previous.atlasCapacity;
        atlasWidth = previous.atlasWidth;
        atlasLevels = previous.atlasLevels;
        gridCols = previous.gridCols;
        gridRows = previous.gridRows;

        blockMatcher = std::move(previous.blockMatcher);
        entityIdMap = std::move(previous.entityIdMap);
        itemIdMap = std::move(previous.itemIdMap);
        std::ranges::copy(previous.fluidIds, fluidIds);
        paletteMap.Reset();

        loading = pool.Submit([this, cfg] {
            auto result = std::make_shared<Converted>();
            result->ok = ReadPack(cfg, result->error);
            return result;
        });
    }

    bool JavaPack::FinishLoading() {
        const bool read = loading.get()->ok;
        loading = {};
        if (!instance)
            instance = previousInstance;
        previousInstance.reset();
        if (!read)
            return false;
        const StaticFiles files{config.noiseTextureResolution, config.noiseTexture, config.textures};
        if (files != staticFiles) {
            DestroyStatic();
            CreateStatic();
            staticFiles = files;
        }
        return true;
    }

    bool JavaPack::IsFullscreenPass(const std::string& progName) {
        static constexpr const char* kPassPrefixes[] = {"composite", "deferred",   "prepare", "final",
                                                        "begin",     "shadowcomp", "setup"};
        for (const char* prefix : kPassPrefixes)
            if (progName.starts_with(prefix))
                return true;
        return false;
    }

    std::string JavaPack::KeyFor(const std::string& n, bool toBackbuffer) const {
        return n + (toBackbuffer ? "#B" : "#O");
    }

    JavaPack::SamplerBind JavaPack::ResolveSampler(const jshader::RhiSampler& s) {
        SamplerBind b;
        b.slot = s.slot;
        b.shadow = s.shadow;
        b.name = s.name;
        const std::string& n = s.name;
        const auto numeric = [&](const char* prefix, int& out) {
            const size_t len = std::strlen(prefix);
            if (n.compare(0, len, prefix) != 0 || n.size() == len)
                return false;
            out = 0;
            for (size_t i = len; i < n.size(); i++) {
                if (!std::isdigit(static_cast<unsigned char>(n[i])) || out > 1000)
                    return false;
                out = out * 10 + (n[i] - '0');
            }
            return true;
        };
        int idx = 0;

        const std::string canonical = CanonicalSamplerName(n);
        const bool needsVolume = s.type.contains("3D");
        if (needsVolume) {
            for (const std::string& stage : {resolvingStage, std::string("*")}) {
                const auto it = customTypedKeys.find(stage + ":" + canonical + ":3D");
                if (it != customTypedKeys.end()) {
                    b.kind = Kind::Custom;
                    b.custom = &customTextures.at(it->second);
                    return b;
                }
            }
        }
        const auto retired = stageTextureOverridesRetired.find(resolvingProgram);
        const int color = jshader::ColorBufferIndex(canonical);
        const bool retiredOverride = retired != stageTextureOverridesRetired.end() && color >= 0 &&
                                     retired->second[static_cast<size_t>(color)];
        for (const std::string& prefix : {"@" + resolvingProgram, resolvingStage, std::string("*")}) {
            if (retiredOverride && prefix == resolvingStage)
                continue;
            const std::string key = prefix + ":" + canonical;
            if (customAtlasKeys.contains(key)) {
                b.kind = Kind::Atlas;
                return b;
            }
            if (const auto found = customTextures.find(key); found != customTextures.end()) {
                const auto& dim = found->second.dim;
                if (dim && (*dim == conduit::texture_dim::tex3d) != needsVolume && !s.type.empty())
                    continue;
                b.kind = Kind::Custom;
                b.custom = &found->second;
                return b;
            }
        }
        if (numeric("colortex", idx) && idx < jshader::kMaxColorTex) {
            b.kind = Kind::Color;
            b.index = idx;
        } else if (n == "gcolor") {
            b.kind = resolvingFullscreen ? Kind::Color : Kind::Atlas;
            b.index = 0;
        } else if (n == "gdepth" || n == "gnormal" || n == "composite") {
            b.kind = Kind::Color;
            b.index = n == "gdepth" ? 1 : (n == "gnormal" ? 2 : 3);
        } else if (n.starts_with("gaux") && n.size() == 5 && n[4] >= '1' && n[4] <= '4') {
            b.kind = Kind::Color;
            b.index = 3 + (n[4] - '0');
        } else if (n == "depthtex0" || n == "gdepthtex") {
            b.kind = Kind::Depth;
            b.index = 0;
        } else if (n == "depthtex1") {
            b.kind = Kind::Depth;
            b.index = 1;
        } else if (n == "depthtex2") {
            b.kind = Kind::Depth;
            b.index = 2;
        } else if (n == "shadowtex0" || n == "shadowtex0HW" || n == "watershadow") {
            b.kind = Kind::ShadowDepth;
            b.index = 0;
        } else if (n == "shadowtex1" || n == "shadowtex1HW") {
            b.kind = Kind::ShadowDepth;
            b.index = 1;
        } else if (n == "shadow") {

            b.kind = Kind::ShadowDepth;
            b.index = resolvingWaterShadow ? 1 : 0;
        } else if (n == "shadowcolor0" || n == "shadowcolor") {
            b.kind = Kind::ShadowColor;
            b.index = 0;
        } else if (n == "shadowcolor1") {
            b.kind = Kind::ShadowColor;
            b.index = 1;
        } else if (n == "noisetex")
            b.kind = Kind::Noise;
        else if (n == "gtexture" || n == "tex" || n == "texture" || n == "iris_texture" ||
                 n == "iris_texture_default")
            b.kind = Kind::Atlas;
        else if (n == "lightmap" || n == "iris_lightmap")
            b.kind = Kind::Lightmap;
        else if (n == "normals")
            b.kind = Kind::Normals;
        else if (n == "specular")
            b.kind = Kind::Specular;
        else if (n == "iris_overlay")
            b.kind = Kind::Overlay;
        else if (const auto img = imageSamplerOf.find(n); img != imageSamplerOf.end()) {
            b.kind = Kind::Image;
            b.index = img->second;
        } else
            b.kind = Kind::Dummy;

        if (resolvingFullscreen && b.kind == Kind::Atlas) {
            b.kind = Kind::Color;
            b.index = 0;
        }
        return b;
    }

    std::vector<JavaPack::SamplerBind>
    JavaPack::ResolveAll(const std::string& progName, const std::vector<jshader::RhiSampler>& samplerList) {
        resolvingWaterShadow = false;
        resolvingStage = TextureStageOf(progName);
        resolvingProgram = progName;
        resolvingFullscreen = IsFullscreenPass(progName);
        for (const jshader::RhiSampler& s : samplerList)
            resolvingWaterShadow = resolvingWaterShadow || s.name == "watershadow";
        std::vector<SamplerBind> out;
        for (const jshader::RhiSampler& s : samplerList)
            out.push_back(ResolveSampler(s));
        return out;
    }

}
