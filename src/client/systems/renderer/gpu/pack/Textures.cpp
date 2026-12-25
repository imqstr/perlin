#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>

#include "client/systems/renderer/gpu/pack/ProgramResources.hpp"
#include "client/systems/renderer/gpu/pack/FeedbackPoolPlan.hpp"
#include "client/systems/renderer/gpu/pack/PackTargetPolicy.hpp"
#include "client/systems/renderer/gpu/pack/PackMipPolicy.hpp"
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

        const char* ImageQualifierOf(conduit::format f) {
            using F = conduit::format;
            switch (f) {
            case F::rgba8_unorm:
                return "rgba8";
            case F::rgba16_float:
                return "rgba16f";
            case F::rgba32_float:
                return "rgba32f";
            case F::r8_unorm:
                return "r8";
            case F::rg8_unorm:
                return "rg8";
            case F::r16_float:
                return "r16f";
            case F::rg16_float:
                return "rg16f";
            case F::r32_float:
                return "r32f";
            case F::rg32_float:
                return "rg32f";
            case F::rgba16_unorm:
                return "rgba16";
            case F::rg16_unorm:
                return "rg16";
            case F::rgb10a2_unorm:
                return "rgb10_a2";
            case F::r11g11b10_float:
                return "r11f_g11f_b10f";
            default:
                return "rgba8";
            }
        }

        conduit::format ToFormat(jshader::BufferFormat f) {
            using B = jshader::BufferFormat;
            switch (f) {
            case B::RGBA8:
                return conduit::format::rgba8_unorm;
            case B::RGBA16:
                return conduit::format::rgba16_unorm;
            case B::RGBA16F:
                return conduit::format::rgba16_float;
            case B::RGBA32F:
                return conduit::format::rgba32_float;
            case B::R8:
                return conduit::format::r8_unorm;
            case B::RG8:
                return conduit::format::rg8_unorm;
            case B::R16F:
                return conduit::format::r16_float;
            case B::RG16F:
                return conduit::format::rg16_float;
            case B::R32F:
                return conduit::format::r32_float;

            case B::RGB8:
                return conduit::format::rgba8_unorm;
            case B::RGB16F:
                return conduit::format::rgba16_float;
            case B::R11F_G11F_B10F:
                return conduit::format::r11g11b10_float;
            case B::RGB10_A2:
                return conduit::format::rgb10a2_unorm;
            case B::RG16:
                return conduit::format::rg16_unorm;
            case B::R16:
                return conduit::format::r16_float;
            case B::RGBA8_SNORM:
                return conduit::format::rgba16_float;
            case B::RGB16:
                return conduit::format::rgba16_unorm;
            case B::RGBA32I:
                return conduit::format::rgba32_float;
            case B::RG32F:
                return conduit::format::rg32_float;
            }
            return conduit::format::rgba8_unorm;
        }

    }
    conduit::texture_handle JavaPack::UploadStaticTexture(const char* name, uint32_t w, uint32_t h,
                                                          const uint8_t* rgba) {
        conduit::texture_desc td;
        td.format = conduit::format::rgba8_unorm;
        td.width = w;
        td.height = h;
        td.name = name;
        const conduit::texture_handle t = gpu.CreateSampled(td);
        if (t) {
            gpu.WriteTexture(t, 0, 0, 0, w, h, rgba);
            owned.push_back(t);
            staticTextures.push_back(t);
        }
        return t;
    }

    conduit::texture_handle JavaPack::LoadPackTexture(const std::string& file) {
        std::string bytes;
        if (!instance->Source().Read(jshader::StripLeadingSlashes(file), bytes))
            return {};
        int w = 0, h = 0, n = 0;
        unsigned char* data = stbi_load_from_memory(reinterpret_cast<const unsigned char*>(bytes.data()),
                                                    static_cast<int>(bytes.size()), &w, &h, &n, 4);
        if (!data)
            return {};
        const conduit::texture_handle t =
            UploadStaticTexture("pack texture", static_cast<uint32_t>(w), static_cast<uint32_t>(h), data);
        stbi_image_free(data);
        return t;
    }

    conduit::texture_handle JavaPack::LoadRawTexture(const jshader::CustomTexture& ct,
                                                     conduit::texture_dim& dim) {
        std::string bytes;
        if (!instance->Source().Read(jshader::StripLeadingSlashes(ct.path), bytes))
            return {};
        const auto channelsOf = [](const std::string& f) {
            if (f.starts_with("rgba") || f.starts_with("bgra"))
                return 4;
            if (f.starts_with("rgb") || f.starts_with("bgr"))
                return 3;
            if (f.starts_with("rg"))
                return 2;
            return 1;
        };
        const int srcChannels = channelsOf(ct.pixelFormat);
        const bool bgr = ct.pixelFormat.starts_with("bgr");
        const std::string& type = ct.pixelType;
        const int srcBytes = type == "float" || type == "int" || type == "unsigned_int"            ? 4
                             : type == "half_float" || type == "short" || type == "unsigned_short" ? 2
                                                                                                   : 1;
        const uint64_t texels = static_cast<uint64_t>(ct.width) * ct.height * ct.depth;
        if (texels == 0 || texels > (1ull << 26) || bytes.size() < texels * srcChannels * srcBytes)
            return {};
        const auto fromHalf = [](uint16_t h) {
            const uint32_t sign = (h >> 15) & 1u, exp = (h >> 10) & 0x1fu, mant = h & 0x3ffu;
            float v;
            if (exp == 0)
                v = std::ldexp(static_cast<float>(mant), -24);
            else if (exp == 31)
                v = mant ? std::numeric_limits<float>::quiet_NaN() : std::numeric_limits<float>::infinity();
            else
                v = std::ldexp(static_cast<float>(mant | 0x400u), static_cast<int>(exp) - 25);
            return sign ? -v : v;
        };
        const auto* src = reinterpret_cast<const uint8_t*>(bytes.data());
        const auto read = [&](uint64_t index) -> float {
            const uint8_t* p = src + index * srcBytes;
            if (type == "float") {
                float f;
                std::memcpy(&f, p, 4);
                return f;
            }
            if (type == "half_float") {
                uint16_t h;
                std::memcpy(&h, p, 2);
                return fromHalf(h);
            }
            if (type == "unsigned_short") {
                uint16_t v;
                std::memcpy(&v, p, 2);
                return static_cast<float>(v) / 65535.0f;
            }
            if (type == "short") {
                int16_t v;
                std::memcpy(&v, p, 2);
                return std::max(-1.0f, static_cast<float>(v) / 32767.0f);
            }
            if (type == "unsigned_int") {
                uint32_t v;
                std::memcpy(&v, p, 4);
                return static_cast<float>(v);
            }
            if (type == "int") {
                int32_t v;
                std::memcpy(&v, p, 4);
                return static_cast<float>(v);
            }
            if (type == "byte")
                return std::max(-1.0f, static_cast<float>(static_cast<int8_t>(*p)) / 127.0f);
            return static_cast<float>(*p) / 255.0f;
        };
        const std::string& internal = ct.internalFormat;
        const int dstChannels = channelsOf(internal) == 3 ? 4 : channelsOf(internal);
        const bool isFloat32 = internal.contains("32f");
        const bool isFloat16 = internal.contains("16f") || internal.contains("11f");
        const bool isUnorm16 =
            !isFloat16 && internal.contains("16") && !internal.contains("16i") && !internal.contains("16u");
        conduit::format fmt;
        int dstBytes;
        if (isFloat32) {
            fmt = dstChannels == 1   ? conduit::format::r32_float
                  : dstChannels == 2 ? conduit::format::rg32_float
                                     : conduit::format::rgba32_float;
            dstBytes = 4;
        } else if (isFloat16) {
            fmt = dstChannels == 1   ? conduit::format::r16_float
                  : dstChannels == 2 ? conduit::format::rg16_float
                                     : conduit::format::rgba16_float;
            dstBytes = 2;
        } else if (isUnorm16 && dstChannels >= 2) {
            fmt = dstChannels == 2 ? conduit::format::rg16_unorm : conduit::format::rgba16_unorm;
            dstBytes = 2;
        } else {
            fmt = dstChannels == 1   ? conduit::format::r8_unorm
                  : dstChannels == 2 ? conduit::format::rg8_unorm
                                     : conduit::format::rgba8_unorm;
            dstBytes = 1;
        }
        std::vector<uint8_t> out(texels * dstChannels * dstBytes);
        for (uint64_t t = 0; t < texels; t++) {
            float v[4] = {0.0f, 0.0f, 0.0f, 1.0f};
            for (int c = 0; c < srcChannels && c < 4; c++)
                v[c] = read(t * srcChannels + c);
            if (bgr)
                std::swap(v[0], v[2]);
            if (srcChannels == 1 && dstChannels == 4)
                v[1] = v[2] = v[0];
            for (int c = 0; c < dstChannels; c++) {
                uint8_t* d = out.data() + (t * dstChannels + c) * dstBytes;
                if (dstBytes == 4) {
                    std::memcpy(d, &v[c], 4);
                } else if (isFloat16) {
                    const uint16_t h = ToHalf(v[c]);
                    std::memcpy(d, &h, 2);
                } else if (dstBytes == 2) {
                    const uint16_t u =
                        static_cast<uint16_t>(std::lround(std::clamp(v[c], 0.0f, 1.0f) * 65535.0f));
                    std::memcpy(d, &u, 2);
                } else {
                    *d = static_cast<uint8_t>(std::lround(std::clamp(v[c], 0.0f, 1.0f) * 255.0f));
                }
            }
        }
        conduit::texture_desc td;
        td.format = fmt;
        td.width = static_cast<uint32_t>(ct.width);
        td.height = static_cast<uint32_t>(ct.height);
        td.depth_or_layers = static_cast<uint32_t>(ct.depth);
        td.dim = ct.dims == 3 ? conduit::texture_dim::tex3d : conduit::texture_dim::tex2d;
        td.name = "pack raw texture";
        const conduit::texture_handle t = gpu.CreateSampled(td);
        if (!t)
            return {};
        const uint64_t slice = static_cast<uint64_t>(ct.width) * ct.height * dstChannels * dstBytes;
        for (int z = 0; z < ct.depth; z++)
            gpu.WriteTexture(t, static_cast<uint32_t>(z), 0, 0, td.width, td.height, out.data() + slice * z);
        owned.push_back(t);
        staticTextures.push_back(t);
        dim = td.dim;
        return t;
    }

    int JavaPack::SamplerForPackTexture(const std::string& file) {
        std::string meta;
        jshader::SamplerFlags flags;
        if (instance->Source().Read(jshader::StripLeadingSlashes(file) + ".mcmeta", meta))
            flags = jshader::ParseSamplerFlags(meta);
        if (flags.blur)
            return flags.clamp ? SLinearClamp : SLinearRepeat;
        return flags.clamp ? SPointClamp : SPointRepeat;
    }

    void JavaPack::CreateStatic() {
        const uint8_t whitePx[4] = {255, 255, 255, 255}, normalPx[4] = {128, 128, 255, 255},
                      blackPx[4] = {0, 0, 0, 0};
        staticTextures.clear();
        white = UploadStaticTexture("pack white", 1, 1, whitePx);
        flatNormal = UploadStaticTexture("pack normal", 1, 1, normalPx);
        blackTex = UploadStaticTexture("pack black", 1, 1, blackPx);
        noise = UploadStaticTexture("pack noise", 1, 1, whitePx);

        const int res = config.noiseTextureResolution;
        const std::vector<uint8_t> generated = jshader::GenerateNoise(res);
        if (const conduit::texture_handle t = UploadStaticTexture(
                "pack noise", static_cast<uint32_t>(res), static_cast<uint32_t>(res), generated.data())) {
            noise = t;
            noiseSampler = SLinearRepeat;
        }
        if (!config.noiseTexture.empty())
            if (const conduit::texture_handle t = LoadPackTexture(config.noiseTexture)) {
                noise = t;
                noiseSampler = SamplerForPackTexture(config.noiseTexture);
            }
        for (const jshader::CustomTexture& ct : config.textures) {
            const std::string key =
                (ct.program.empty() ? ct.stage : "@" + ct.program) + ":" + CanonicalSamplerName(ct.sampler);
            if (customTextures.contains(key))
                continue;
            if (ct.raw) {
                conduit::texture_dim dim = conduit::texture_dim::tex2d;
                if (const conduit::texture_handle t = LoadRawTexture(ct, dim)) {
                    customTextures[key] = {t, SamplerForPackTexture(ct.path), dim};
                    if (dim == conduit::texture_dim::tex3d)
                        customTypedKeys[ct.stage + ":" + CanonicalSamplerName(ct.sampler) + ":3D"] = key;
                } else {
                    Log("jshader", "texture {}: raw data {} could not be loaded", ct.sampler.c_str(),
                        ct.path.c_str());
                }
                continue;
            }
            if (ct.path.starts_with("minecraft:") && ct.path.contains("atlas/blocks")) {
                customAtlasKeys.insert(key);
                continue;
            }
            if (const conduit::texture_handle t = LoadPackTexture(ct.path)) {
                customTextures[key] = {t, SamplerForPackTexture(ct.path), {}};
            } else {
                Log("jshader", "texture {}: {} could not be loaded", ct.sampler.c_str(), ct.path.c_str());
            }
        }
    }

    std::set<std::string> JavaPack::UsageProgramNames() const {
        std::set<std::string> names;
        for (const jshader::ProgramInfo& p : jshader::StandardPrograms())
            names.insert(p.name);
        for (const char* base : {"setup", "begin", "prepare", "deferred", "composite", "shadowcomp"})
            for (const std::string& n : instance->PassChain(base))
                names.insert(n);
        names.insert("final");
        return names;
    }

    jshader::ShaderUsage JavaPack::CollectUsage() {
        shadowReadsHistory = false;
        jshader::ShaderUsage total;
        for (const std::string& name : UsageProgramNames()) {
            if (!instance->ProgramExists(name))
                continue;
            const auto src = instance->Program(name);
            if (!src || !src->found)
                continue;
            const bool raster = name == "shadow" || name.starts_with("shadow_") || name == "dh_shadow";
            const auto scan = [&](std::string_view text) {
                const auto usage = jshader::ScanShaderText(text);
                if (raster && (usage.shadowTex1 || text.contains("\\") || text.contains("##")))
                    shadowReadsHistory = true;
                total.Merge(usage);
            };
            scan(src->vertex.text);
            scan(src->fragment.text);
            scan(src->geometry.text);
            scan(src->tessControl.text);
            scan(src->tessEvaluation.text);
            for (const jshader::ExpandedSource& kernel : src->compute)
                scan(kernel.text);
            const bool shadowRaster =
                name == "shadow" || name.starts_with("shadow_") || jshader::ShadowComposite(name);
            if (shadowRaster && (!src->fragment.text.empty() || !src->vertex.text.empty())) {
                total.shadow = true;
                if (src->hasDrawBuffersTag) {
                    for (int b : src->drawBuffers)
                        if (b >= 0 && b < static_cast<int>(total.shadowColor.size()))
                            total.shadowColor[static_cast<size_t>(b)] = true;
                } else {
                    const auto count = src->fragment.text.empty()
                                           ? size_t{1}
                                           : jshader::FragmentOutputCount(src->fragment.text);
                    for (size_t b = 0; b < total.shadowColor.size() && b < count; ++b)
                        total.shadowColor[b] = true;
                }
            } else if (name != "final") {
                if (src->hasDrawBuffersTag) {
                    for (int b : src->drawBuffers)
                        if (b >= 0 && b < jshader::kMaxColorTex)
                            total.colorTex[static_cast<size_t>(b)] = true;
                } else if (!src->fragment.text.empty()) {
                    const auto count = jshader::FragmentOutputCount(src->fragment.text);
                    for (size_t b = 0; b < total.colorTex.size() && b < count; ++b)
                        total.colorTex[b] = true;
                }
            }
        }
        return total;
    }

    void JavaPack::ApplyUsage(const jshader::ShaderUsage& usage) {
        bufs[0].used = true;
        for (size_t i = 0; i < usage.colorTex.size(); i++) {
            bufs[i].used = bufs[i].used || usage.colorTex[i];
            bufs[i].asImage = bufs[i].asImage || usage.colorImage[i];
            bufs[i].used = bufs[i].used || usage.colorImage[i];
        }
        for (size_t i = 0; i < usage.shadowColor.size(); i++)
            shadowColorUsed[i] = shadowColorUsed[i] || usage.shadowColor[i];
        for (const auto& [name, pc] : config.programs)
            if (jshader::ShadowComposite(name))
                for (const auto& [index, flip] : pc.flip)
                    if (flip && index >= 0 && index < 2)
                        shadowColorUsed[index] = true;
        shadowUsed = shadowUsed || usage.shadow || shadowColorUsed[0] || shadowColorUsed[1];
        shadowTex1Used = usage.shadowTex1;
        depthTexUsed[1] = usage.depthTex1;
        depthTexUsed[2] = usage.depthTex2;
    }

    void JavaPack::CreateImplicitImages() {
        for (int i = 0; i < jshader::kMaxColorTex; i++) {
            Buffer& b = bufs[static_cast<size_t>(i)];
            const std::string name = "colorimg" + std::to_string(i);
            if (!b.asImage || imageSlotOf.contains(name))
                continue;
            if (images.size() >= kImageSlots) {
                Log("jshader", "{}: no image slot left for the implicit image", name.c_str());
                b.asImage = false;
                continue;
            }
            Image img;
            img.colorBuffer = i;
            img.format = ToFormat(config.color[static_cast<size_t>(i)].format);
            img.info.name = name;
            img.info.internalFormat = ImageQualifierOf(img.format);
            imageSlotOf[name] = static_cast<int>(images.size());
            images.push_back(std::move(img));
        }
    }

    void JavaPack::ScanUsage() {
        depthTexUsed[0] = true;
        ApplyUsage(CollectUsage());
        for (const auto& [name, program] : config.programs)
            for (const auto& [index, flip] : program.flip)
                if (flip && index >= 0 && index < jshader::kMaxColorTex) {
                    bufs[static_cast<size_t>(index)].used = true;
                }
        CreateImplicitImages();
        config.shadowEnabled = instance->ProgramExists("shadow") && instance->ProgramEnabled("shadow");
        if (config.shadowEnabled)
            shadowUsed = true;
    }

    uint32_t JavaPack::ColorMipCount(size_t index) const {
        const jshader::BufferSetup& cfg = config.color[index];
        return PackMipCount(bufs[index].w, bufs[index].h, cfg.mipmap,
                            gpu.Caps().format_support(ToFormat(cfg.format)));
    }

    bool JavaPack::CreateColorTexture(size_t index, int slot) {
        Buffer& b = bufs[index];
        const auto usage = conduit::texture_usage::color_target | conduit::texture_usage::sampled |
                           conduit::texture_usage::copy_src | conduit::texture_usage::copy_dst |
                           (b.asImage ? conduit::texture_usage::storage : conduit::texture_usage{});
        b.tex[slot] = MakeTexture(b.w, b.h, ToFormat(config.color[index].format), usage,
                                  b.asImage ? "pack color (image)" : "pack color", ColorMipCount(index));
        return static_cast<bool>(b.tex[slot]);
    }

    conduit::texture_handle JavaPack::ColorTexture(size_t index) {
        Buffer& b = bufs[index];
        if (b.used && !b.tex[b.cur] && CreateColorTexture(index, b.cur))
            DeferClear({b.tex[b.cur], b.clearColor, b.w, b.h});
        return b.used ? b.tex[b.cur] : conduit::texture_handle{};
    }

    // Packs name many buffers in shared code that none of their compiled programs uses.
    std::array<bool, jshader::kMaxColorTex> JavaPack::ColorBuffersInUse() const {
        std::array<bool, jshader::kMaxColorTex> inUse{};
        inUse[0] = true;
        for (const auto& [key, program] : programs) {
            for (const SamplerBind& sampler : program->samplers)
                if (sampler.kind == Kind::Color)
                    inUse[static_cast<size_t>(sampler.index)] = true;
            for (const int index : program->attachments)
                if (index >= 0 && index < jshader::kMaxColorTex)
                    inUse[static_cast<size_t>(index)] = true;
        }
        for (size_t i = 0; i < inUse.size(); ++i)
            inUse[i] = bufs[i].used && (inUse[i] || bufs[i].needsAlternate || bufs[i].asImage);
        return inUse;
    }

    bool JavaPack::CreateTargets(uint32_t w, uint32_t h) {
        width = w;
        height = h;
        const auto renderable = [&](jshader::BufferFormat& f, bool& linear, bool mipmap = false) {
            const conduit::format_use use = gpu.Caps().format_support(ToFormat(f));
            // Shader packs store packed IDs, bit fields and history in these
            // targets. Quietly substituting half floats corrupts their data.
            using F = jshader::BufferFormat;
            const bool exact = f == F::RGBA32F || f == F::R32F || f == F::RG32F || f == F::RGBA32I ||
                               f == F::RGBA16 || f == F::RGB16 || f == F::RG16 || f == F::R16;
            if (gpu.Api() != conduit::api::gles && gpu.Api() != conduit::api::opengl &&
                gpu.Api() != conduit::api::webgpu && use == conduit::format_use::none)
                return true;
            if (exact) {
                const auto choice = ChooseExactPackTarget(use, linear, gpu.Api() == conduit::api::webgpu);
                if (!choice.valid) {
                    Log("jshader", "required high-precision buffer format {} unsupported (no lossy fallback)",
                        static_cast<int>(f));
                    return false;
                }
                linear = choice.linear;
                return true;
            }
            // WebGPU's fixed Java sampler layout declares filterable floats.
            if (gpu.Api() == conduit::api::webgpu &&
                !conduit::has(use, conduit::format_use::sampled_linear)) {
                if (conduit::has(gpu.Caps().format_support(conduit::format::rgba16_float),
                                 conduit::format_use::sampled_linear)) {
                    Log("jshader", "WebGPU buffer format {} is not filterable; using RGBA16F",
                        static_cast<int>(f));
                    f = jshader::BufferFormat::RGBA16F;
                    return true;
                }
                return false;
            }
            // RGBA16F can represent every finite R11G11B10F value and can
            // supply mipmaps on devices that lack blits for the packed format.
            const bool needsMipBlit = mipmap && f == F::R11F_G11F_B10F;
            const auto choice =
                ChoosePackTarget(use, gpu.Caps().format_support(conduit::format::rgba16_float), linear,
                                 (gpu.Api() == conduit::api::gles || gpu.Api() == conduit::api::opengl) ||
                                     gpu.Api() == conduit::api::webgpu,
                                 needsMipBlit);
            if (!choice.valid) {
                Log("jshader",
                    "buffer format {} and RGBA16F cannot be used as sampled blendable render targets on this GPU",
                    static_cast<int>(f));
                return false;
            }
            if (choice.fallback) {
                Log("jshader",
                    "buffer format {} is unsupported for the requested render/sampler usage; using RGBA16F",
                    static_cast<int>(f));
                f = jshader::BufferFormat::RGBA16F;
            }
            if (linear && !choice.linear)
                Log("jshader", "linear sampling unsupported for this buffer; using nearest sampling");
            linear = choice.linear;
            return true;
        };
        for (int i = 0; i < jshader::kMaxColorTex; i++) {
            const size_t index = static_cast<size_t>(i);
            if (bufs[index].used && !bufs[index].asImage &&
                !renderable(config.color[index].format, config.color[index].linear,
                            config.color[index].mipmap))
                return false;
        }
        for (int i = 0; i < 2; ++i)
            if (shadowColorUsed[i] && !renderable(config.shadowColorFormat[i], config.shadowColorLinear[i],
                                                  config.shadowColorMipmap[i]))
                return false;
        constexpr conduit::texture_usage kColor =
            conduit::texture_usage::color_target | conduit::texture_usage::sampled |
            conduit::texture_usage::copy_src | conduit::texture_usage::copy_dst;
        const auto inUse = ColorBuffersInUse();
        for (int i = 0; i < jshader::kMaxColorTex; i++) {
            const auto index = static_cast<size_t>(i);
            Buffer& b = bufs[index];
            if (!b.used)
                continue;
            const jshader::BufferSetup& cfg = config.color[static_cast<size_t>(i)];
            b.w = cfg.fixedWidth > 0
                      ? static_cast<uint32_t>(cfg.fixedWidth)
                      : std::max(1u, static_cast<uint32_t>(static_cast<float>(w) * cfg.scaleX));
            b.h = cfg.fixedHeight > 0
                      ? static_cast<uint32_t>(cfg.fixedHeight)
                      : std::max(1u, static_cast<uint32_t>(static_cast<float>(h) * cfg.scaleY));
            if (!ColorMipCount(index)) {
                lastError = "colortex" + std::to_string(i) +
                            ": requested mipmap generation is unsupported for this format/backend";
                return false;
            }
            b.cur = 0;
            if (inUse[index] && !CreateColorTexture(index, 0))
                return false;
            if (b.asImage)
                b.tex[1] = b.tex[0];
            else if (b.needsAlternate && !CreateColorTexture(index, 1))
                return false;
        }
        constexpr conduit::texture_usage kDepth =
            conduit::texture_usage::depth_target | conduit::texture_usage::sampled |
            conduit::texture_usage::copy_src | conduit::texture_usage::copy_dst;
        for (size_t i = 0; i < 3; ++i) {
            if (i && !depthTexUsed[i])
                continue;
            const uint32_t mips = PackMipCount(w, h, i == 0 && config.depthMipmap,
                                               gpu.Caps().format_support(conduit::format::d32_float));
            if (!mips) {
                lastError = "requested depthtex0 mipmaps unsupported by this renderer";
                return false;
            }
            depth[i] = MakeTexture(w, h, conduit::format::d32_float, kDepth, "pack depth", mips);
            if (!depth[i])
                return false;
        }
        if (shadowUsed) {
            const uint32_t res = static_cast<uint32_t>(config.shadowMapResolution);
            const auto support = gpu.Caps().format_support(conduit::format::d32_float);
            const uint32_t m0 = PackMipCount(res, res, config.shadowMipmap[0], support);
            const uint32_t m1 = shadowTex1Used ? PackMipCount(res, res, config.shadowMipmap[1], support) : 1;
            if (!m0 || !m1) {
                lastError = "requested shadow depth mipmaps unsupported by this renderer";
                return false;
            }
            shadowDepth = MakeTexture(res, res, conduit::format::d32_float, kDepth, "pack shadow depth", m0);
            if (shadowTex1Used)
                shadowDepthNoTranslucents = MakeTexture(res, res, conduit::format::d32_float, kDepth,
                                                        "pack shadow depth (no translucents)", m1);
            for (int i = 0; i < 2; i++) {
                if (!shadowColorUsed[i])
                    continue;
                const auto format = ToFormat(config.shadowColorFormat[i]);
                const uint32_t mips =
                    PackMipCount(res, res, config.shadowColorMipmap[i], gpu.Caps().format_support(format));
                if (!mips) {
                    lastError = "requested shadow color mipmaps unsupported by this renderer";
                    return false;
                }
                shadowColor[i] = MakeTexture(res, res, format, kColor, "pack shadow color", mips);
                if (shadowCompositeTargets) {
                    shadowColorAlt[i] =
                        MakeTexture(res, res, format, kColor, "pack shadow color alternate", mips);
                    if (!shadowColorAlt[i]) {
                        lastError = "could not allocate shadow composite alternate target";
                        return false;
                    }
                }
            }
            if (!shadowDepth || (shadowTex1Used && !shadowDepthNoTranslucents) ||
                (shadowColorUsed[0] && !shadowColor[0]) || (shadowColorUsed[1] && !shadowColor[1])) {
                lastError = "could not allocate shader pack shadow attachments";
                return false;
            }
        }
        for (Image& img : images)
            if (img.colorBuffer >= 0) {
                const Buffer& b = bufs[static_cast<size_t>(img.colorBuffer)];
                img.tex = b.tex[0];
                img.w = b.w;
                img.h = b.h;
                img.d = 1;
            }
        return gpu.Api() == conduit::api::webgpu || CreateStorage();
    }

    void JavaPack::DestroyTargets() {
        mipValidity.clear();
        pendingClears.clear();
        pendingImageWrites.clear();
        setupDone = false;
        resetPackHistory = true;
        conduit::device& dev = gpu.Dev();
        for (auto& kv : groups)
            dev.destroy(kv.second);
        groups.clear();
        recentGroups.clear();
        std::vector<conduit::texture_handle> keep;
        for (conduit::texture_handle t : owned) {
            bool persistent = t == white || t == flatNormal || t == blackTex || t == noise ||
                              std::ranges::find(staticTextures, t) != staticTextures.end();
            for (auto& kv : customTextures)
                persistent = persistent || kv.second.texture == t;
            if (persistent) {
                keep.push_back(t);
            } else {
                gpu.DestroyTexture(t);
            }
        }
        owned = keep;
        for (auto& kv : imageGroups)
            dev.destroy(kv.second);
        imageGroups.clear();
        if (bufferGroup)
            dev.destroy(bufferGroup);
        bufferGroup = {};
        for (conduit::buffer_handle& b : ssbo)
            if (b) {
                dev.destroy(b);
                b = {};
            }
        for (conduit::buffer_handle* b : {&dummySsbo, &zeroBuffer})
            if (*b) {
                dev.destroy(*b);
                *b = {};
            }
        zeroBytes = 0;
        for (Image& img : images)
            img.tex = {};
        dummyStorage = {};
        for (Buffer& b : bufs)
            b.tex[0] = b.tex[1] = {};
        sharedDepthSnapshot = false;
        depth[0] = depth[1] = depth[2] = {};
        shadowDepth = {};
        shadowDepthNoTranslucents = {};
        sharedShadowSnapshot = false;
        shadowCleared = false;
        tracker.ForgetShadow();
        shadowReuse = false;
        shadowPartial = shadowCacheValid = false;
        shadowCacheDepth = shadowCacheColor[0] = shadowCacheColor[1] = {};
        feedback.clear();
        shadowColor[0] = shadowColor[1] = {};
        shadowColorAlt[0] = shadowColorAlt[1] = {};
        shadowColorFlipped[0] = shadowColorFlipped[1] = false;
    }

}
