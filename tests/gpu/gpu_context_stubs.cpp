#include "client/systems/resources/ShaderPack.hpp"

namespace perlin {
    struct ShaderPack::Impl {};
    ShaderPack::ShaderPack() = default;
    ShaderPack::~ShaderPack() = default;
    ShaderPack& ShaderPack::Instance() {
        static ShaderPack pack;
        return pack;
    }
    namespace {
        bool gBundled = false;
        bool gPathTracing = false;
    }
    void TestSetBundledPack(bool on) {
        gBundled = on;
    }
    void TestSetPathTracing(bool on) {
        gPathTracing = on;
    }
    bool ShaderPack::Active() const {
        return gBundled;
    }
    bool ShaderPack::Bundled() const {
        return gBundled;
    }
    bool ShaderPack::Flag(const std::string& name, bool fallback) const {
        if (name == "softwareRayTracing")
            return gPathTracing;
        return name == "sceneCopy" && gBundled ? true : fallback;
    }
}
