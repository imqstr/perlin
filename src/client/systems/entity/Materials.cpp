#include <algorithm>
#include <mutex>
#include "client/systems/entity/Materials.hpp"
#include "util/Strings.hpp"

namespace perlin::entity {
    namespace {}

    MaterialInfo MaterialLibrary::Builtin(const std::string& rawName) {
        static const material::Db defaults = [] {
            material::Db db;
            db.Load(material::Mode::Fancy, "");
            db.Resolve();
            db.InstallBuiltins();
            return db;
        }();
        const material::Def* def = defaults.Find(rawName);
        if (!def)
            def = defaults.Find("entity_alphatest");
        return InfoFromDef(*def);
    }

    float MaterialInfo::AlphaCutoff(bool javaEdition, bool splitGlow, float tintAlpha) const {
        constexpr float kAnyAlpha = 0.5f / 255.0f, kJavaCutout = 0.1f, kBedrockCutout = 0.5f;
        if (blend == Blend::Opaque)
            return 0.0f;
        if (blend != Blend::AlphaTest)
            return 0.01f;
        // The alpha of a glowing texture stores its glow.
        if ((emissive == 1 || emissive == 3) && !splitGlow)
            return kAnyAlpha;
        if (javaEdition || emissive != 0 || colorMask)
            return kJavaCutout;
        // Bedrock compares the texture alone, so a faded layer keeps the same outline.
        return std::max(kJavaCutout, kBedrockCutout * tintAlpha);
    }

    MaterialInfo InfoFromDef(const material::Def& def) {
        MaterialInfo m;
        m.resolved = true;
        const bool blending = def.Blending();
        const bool additive = blending && def.blendDst == BlendFactor::One;
        if (blending)
            m.blend = additive ? MaterialInfo::Blend::Additive : MaterialInfo::Blend::Alpha;
        else if (def.Define("ALPHA_TEST"))
            m.blend = MaterialInfo::Blend::AlphaTest;
        else
            m.blend = !def.sourcePass.empty() || str::Lower(def.name).starts_with("opaque")
                          ? MaterialInfo::Blend::Opaque
                          : MaterialInfo::Blend::AlphaTest;
        m.customBlend = blending && def.blendSet;
        m.blendSrc = def.blendSrc;
        m.blendDst = def.blendDst;
        m.depthFunc = def.depthFunc;
        m.depthTest = def.DepthTest();
        m.depthWrite = def.DepthWrite() && !additive;
        m.colorWrite = def.ColorWrite();
        m.alphaWrite = def.AlphaWrite();
        m.alphaToCoverage = def.AlphaToCoverage();
        m.cull = def.Cull();
        m.noCull = def.NoCull();
        m.depthBias = def.depthBias;
        m.skinning = def.Define("USE_SKINNING");
        m.glint = def.Define("GLINT");
        m.hurtTint = def.Define("USE_OVERLAY") && !additive;
        const bool layer = def.Define("PERLIN_EMISSIVE_LAYER");
        m.emissive = layer || additive                 ? 2
                     : def.Define("USE_ONLY_EMISSIVE") ? 3
                     : def.Define("USE_EMISSIVE")      ? 1
                                                       : 0;
        m.faceShading = !def.removedDefines.contains("FANCY");
        if (!layer && (def.Define("USE_COLOR_MASK") || str::Lower(def.name) == "sheep")) {
            m.colorMask = true;
            if (!blending)
                m.blend = MaterialInfo::Blend::AlphaTest;
        }
        return m;
    }

    void MaterialLibrary::Load(const std::string& root, material::Registry& registry) {
        registry.SetRoot(root);
        LoadDetached(root, registry.ModeValue());
    }

    void MaterialLibrary::LoadDetached(const std::string& root, material::Mode mode) {
        resolvedInfo.clear();
        db.Load(mode, root);
        ResolveKnown();
    }

    void MaterialLibrary::AddDirectory(const std::string& dir) {
        resolvedInfo.clear();
        db.AddPackDirectory(dir);
        ResolveKnown();
    }

    void MaterialLibrary::ResolveKnown() {
        db.Resolve();
        db.InstallBuiltins();
        known.clear();
        for (const std::string& name : db.Names())
            known.emplace(name, InfoFromDef(*db.Find(name)));
    }

    MaterialInfo MaterialLibrary::Find(const std::string& name) const {
        if (const auto it = known.find(name); it != known.end())
            return it->second;
        {
            std::shared_lock lock(resolvedLock.mutex);
            if (const auto it = resolvedInfo.find(name); it != resolvedInfo.end())
                return it->second;
        }
        const material::Def* d = db.Find(name);
        const MaterialInfo info = d ? InfoFromDef(*d) : Builtin(str::Lower(name));
        std::unique_lock lock(resolvedLock.mutex);
        if (resolvedInfo.size() < 4096)
            resolvedInfo.emplace(name, info);
        return info;
    }
}
