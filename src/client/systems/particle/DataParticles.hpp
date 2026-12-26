#pragma once
#include "client/systems/config/ParticleDensity.hpp"
#include "client/systems/particle/BlockExplosion.hpp"
#include <cstdint>
#include <functional>
#include <future>
#include <memory>
#include <optional>
#include <random>
#include <string>
#include <unordered_map>
#include <vector>

#include <glm/glm.hpp>

#include "client/systems/actor/Molang.hpp"
#include "util/JsonValue.hpp"

namespace perlin {
    struct Frustum;
}

namespace perlin::particle {
    struct CustomQuad {
        glm::dvec3 centre{0.0};
        glm::vec3 right{1.0f, 0.0f, 0.0f};
        glm::vec3 up{0.0f, 1.0f, 0.0f};
        uint32_t abgr = 0xFFFFFFFFu;
        float u0 = 0, v0 = 0, u1 = 1, v1 = 1;
        std::string texture;
        int blend = 0;
        int8_t blockLight = -1, skyLight = -1;
    };

    struct CameraView {
        glm::dvec3 position{0.0};
        glm::vec3 right{1.0f, 0.0f, 0.0f};
        glm::vec3 up{0.0f, 1.0f, 0.0f};
        glm::vec3 forward{0.0f, 0.0f, 1.0f};
        const Frustum* frustum = nullptr;
    };

    struct DataWorld {
        std::function<bool(int, int, int)> solid;
        std::function<glm::vec3(const glm::dvec3&)> light;
        std::function<glm::ivec2(const glm::dvec3&)> lightLevels;
    };

    class DataParticles {
    public:
        // Each entry is the folder of a pack or a single particle file; later ones win.
        void Configure(const std::vector<std::string>& packDirs);
        void PollConfiguration();
        // Loads synchronously; for tools and tests that need the definitions now.
        void ConfigureNow(const std::vector<std::string>& packDirs);
        bool Has(const std::string& identifier) const;

        bool Spawn(const std::string& identifier, const glm::dvec3& at,
                   const std::string& molangVariables = {}, const std::string& preScript = {});
        bool SpawnBedrockEvent(int event, const glm::dvec3& at, int data);
        // False when no loaded pack defines the explosion smoke.
        bool SpawnBlockExplosion(const BlockExplosion& explosion);
        void Update(float dt, const DataWorld& world);
        void SetDensity(int percent) {
            density.percent = percent;
        }
        enum class Output { Append, Replace };
        void Collect(const CameraView& camera, const DataWorld& world, std::vector<CustomQuad>& out,
                     Output mode = Output::Append) const;
        size_t Count() const;
        void Clear();

    private:
        std::unordered_map<std::string, std::shared_ptr<molang::Expr>> preScripts;
        using ExprPtr = std::shared_ptr<molang::Expr>;

        struct Curve {
            std::string name;
            molang::Symbol symbol = molang::NoSymbol;
            std::string type;
            ExprPtr input, range;
            std::vector<ExprPtr> nodes;
        };

        struct GradientStop {
            float at = 0;
            glm::vec4 color{1.0f};
            // Set for channels written as expressions; `color` holds the constant ones.
            ExprPtr channel[4];
        };

        struct Gradient {
            std::vector<GradientStop> stops;
            bool dynamic = false;
        };

        struct Def {
            std::string identifier;
            std::string texture = "textures/particle/particles";
            int blend = 0;
            std::vector<Curve> curves;

            int rateKind = 0;
            ExprPtr instantCount, steadyRate, steadyMax;
            int lifeKind = 0;
            ExprPtr activeTime, sleepTime, activation, expiration;
            std::vector<ExprPtr> creation, perUpdate;
            bool localPosition = false, localRotation = false, localVelocity = false;

            int shape = 0;
            ExprPtr offset[3], halfDim[3], normal[3], radius, dir[3];
            int dirMode = 0;

            ExprPtr spin, spinRate;
            ExprPtr speed[3];
            ExprPtr particleLife;
            ExprPtr particleExpire;
            ExprPtr particleUpdate, particleRender;
            ExprPtr accel[3];
            ExprPtr drag;
            ExprPtr rotAccel, rotDrag;
            ExprPtr relPos[3];
            bool parametric = false;
            bool dynamic = false;

            bool collide = false;
            ExprPtr collideRadius;
            float restitution = 0.0f, collideDrag = 0.0f;
            bool expireOnContact = false;

            ExprPtr size[2];
            enum class Facing { Camera, Upright, XY, XZ, YZ, Direction };
            Facing facing = Facing::Camera;
            float minSpeed = 0.01f;
            float texW = 16, texH = 16;
            ExprPtr uv[2], uvSize[2];
            bool flipbook = false;
            ExprPtr baseUv[2], sizeUv[2];
            float stepUv[2] = {0, 0};
            ExprPtr fps, maxFrame;
            bool stretch = false, loop = false;

            ExprPtr color[4];
            bool hasColor = false;
            ExprPtr interpolant;
            Gradient gradient;
            bool hasGradient = false;
            bool lit = true;
            bool valid = false;
            float fixedRadius = -1.0f;
            bool constantEmitter = false, constantMotion = false, constantAppearance = false,
                 constantSpawn = false;
        };

        struct Emitter {
            const Def* def = nullptr;
            glm::dvec3 origin{0.0};
            double age = 0;
            double lifetime = 0;
            double spawnDebt = 0;
            bool done = false;
            bool fired = false;
            bool eventBurst = false;
            bool singleCycle = false;
            float random[4] = {0, 0, 0, 0};
            molang::VariableTable variables;
            int alive = 0;
        };

        struct Particle {
            const Def* def = nullptr;
            size_t emitter = 0;
            uint64_t emitterId = 0;
            glm::dvec3 pos{0.0}, vel{0.0};
            double age = 0, lifetime = 1;
            float rotation = 0, rotationRate = 0;
            float random[4] = {0, 0, 0, 0};
            glm::dvec3 origin{0.0};
        };

        struct Live {
            Emitter e;
            uint64_t id = 0;
        };

        using DefMap = std::unordered_map<std::string, Def>;
        static void LoadFile(const std::string& path, DefMap& out);
        static void LoadTint(const json::Value& color, Def& d);
        static void LoadDirectory(const std::string& dir, DefMap& out);
        static std::string PackKey(const std::vector<std::string>& dirs);
        // Scanning pack folders and parsing every particle file (seconds for a
        // large server pack) runs on a background thread; Configure swaps the
        // result in on the render thread once it is ready.
        struct Loaded {
            std::string key;
            bool changed = false;
            DefMap defs;
        };
        std::future<Loaded> pending;
        std::vector<std::string> loadingDirs, requestedDirs;
        struct Group {
            std::vector<uint32_t> indices;
            std::vector<std::vector<double>> results;
            std::vector<uint8_t> scalarLanes;
            bool batched = false;
        };
        struct Groups;
        void Prepare(molang::Scope& scope, const Emitter& e, const Particle* p) const;
        // Evaluates expressions for particles of one definition as
        // structure-of-arrays batches. Returns false when the definition must
        // use per-particle scopes (variable writes or random numbers); lanes
        // whose inputs are not plain numbers are flagged in `scalarLanes`.
        bool EvaluateGroup(const Def& d, std::span<const uint32_t> indices,
                           std::span<const ExprPtr* const> exprs, std::vector<std::vector<double>>& results,
                           std::vector<uint8_t>& scalarLanes) const;
        Density density;
        bool SpawnEmitter(const std::string& identifier, const glm::dvec3& at,
                          molang::VariableTable variables, const std::string& preScript = {});
        void EvictOldestEmitters();
        glm::vec4 GradientColor(const Def& d, float t, molang::Scope& scope) const;
        void SpawnOne(Live& live, int limit = 4096);
        void SpawnSample(Live& live);
        double Rand() const;

        mutable std::mt19937 rng{0x5eed};
        std::string key;
        std::unordered_map<std::string, Def> defs;
        std::vector<Live> emitters;
        std::vector<Particle> particles;
        uint64_t nextEmitter = 1;
        std::vector<size_t> ownerRemap;
        molang::Scope spawnScope;
    };
}
