#pragma once
#include <shared_mutex>
#include "client/systems/gfx/MaterialDb.hpp"
#include "client/systems/gfx/RenderStates.hpp"

#include <cstdint>
#include <string>
#include <unordered_map>

namespace perlin::entity {
    struct MaterialInfo {
        enum class Blend : uint8_t { Opaque, AlphaTest, Alpha, Additive };
        Blend blend = Blend::AlphaTest;
        bool depthWrite = true;
        bool noCull = false;
        uint8_t emissive = 0;
        bool hurtTint = true;
        bool resolved = false;
        bool customBlend = false;
        BlendFactor blendSrc = BlendFactor::SrcAlpha;
        BlendFactor blendDst = BlendFactor::InvSrcAlpha;
        DepthFunc depthFunc = DepthFunc::LessEqual;
        bool depthTest = true;
        bool colorWrite = true;
        bool alphaWrite = true;
        bool alphaToCoverage = false;
        CullMode cull = CullMode::Back;
        float depthBias = 0.0f;
        bool glint = false;
        bool skinning = false;
        bool colorMask = false;

        bool faceShading = true;

        // Texels at or below this alpha, once multiplied by the tint, are not drawn. A split glow
        // texture has already been reduced to binary alpha.
        float AlphaCutoff(bool javaEdition, bool splitGlow, float tintAlpha) const;
    };

    MaterialInfo InfoFromDef(const material::Def& def);

    class MaterialLibrary {
    public:
        void Load(const std::string& root, material::Registry& registry);
        void LoadDetached(const std::string& root, material::Mode mode);
        void AddDirectory(const std::string& dir);
        MaterialInfo Find(const std::string& name) const;
        const material::Def* Def(const std::string& name) const {
            return db.Find(name);
        }
        size_t CustomCount() const {
            return db.Count();
        }
        static MaterialInfo Builtin(const std::string& name);

    private:
        void ResolveKnown();
        material::Db db;
        std::unordered_map<std::string, MaterialInfo> known;
        // Names that no pack defines.
        mutable std::unordered_map<std::string, MaterialInfo> resolvedInfo;
        // Poses are built on frame workers, which share this cache.
        // Reloads swap whole libraries on the render thread, outside parallel pose work, so a
        // moved library simply gets a fresh lock.
        struct MovableLock {
            mutable std::shared_mutex mutex;
            MovableLock() = default;
            MovableLock(MovableLock&&) noexcept {}
            MovableLock& operator=(MovableLock&&) noexcept {
                return *this;
            }
        } resolvedLock;
    };
}
