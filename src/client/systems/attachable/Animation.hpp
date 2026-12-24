#pragma once
#include "client/systems/actor/Molang.hpp"
#include "util/JsonValue.hpp"

#include <glm/glm.hpp>

#include <functional>
#include <map>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace perlin::attachable {
    inline thread_local bool gFirstPersonPose = false;
    using Json = json::Value;

    struct BoneXform {
        glm::vec3 position{0.0f};
        glm::vec3 rotation{0.0f};
        glm::vec3 scale{1.0f};
        bool entityRelativeRotation = false;
    };
    // Looked up by bone name for every channel of every animation, per entity per frame; no code
    // depends on bone order (ResolveMatrices walks the geometry's bones).
    using Pose = std::unordered_map<std::string, BoneXform>;

    struct Vec3Expr {
        std::shared_ptr<molang::Expr> e[3];
        bool present = false;
        glm::vec3 Eval(molang::Scope& scope) const;
    };

    struct Keyframe {
        float time = 0;
        bool catmullRom = false;
        Vec3Expr pre, post;
    };

    struct Channel {
        bool present = false;
        Vec3Expr constant;
        std::vector<Keyframe> keys;
        bool orderedFiniteKeys = false;
        glm::vec3 Eval(molang::Scope& scope, float time) const;
    };

    struct BoneAnimation {
        Channel rotation, position, scale;
        // "relative_to": {"rotation": "entity"} turns the bone apart from its parents.
        bool entityRelativeRotation = false;
    };

    struct ParticleCue {
        std::string effect, locator, preScript;
    };

    struct Animation {
        enum class Loop { No, Yes, HoldOnLastFrame } loop = Loop::No;
        float length = 0;
        bool overridePrevious = false;
        std::shared_ptr<molang::Expr> animTimeUpdate;
        std::shared_ptr<molang::Expr> blendWeight;
        std::shared_ptr<molang::Expr> startDelay; // seconds
        std::map<std::string, BoneAnimation> bones;

        std::vector<std::pair<float, ParticleCue>> particles;
    };

    struct AnimationClock {
        double start = 0;
        double sample = 0;
        double evaluatedAt = -1;
        // A clip that repeats is finished too once it has played through.
        bool finished = false;

        double Update(const Animation& animation, molang::Scope& scope, double now, double& animTime);
    };

    class AnimationLibrary {
    public:
        // A resource-pack overlay supersedes matching lower-priority style overrides.
        void LoadAnimations(const std::string& text, AnimationLibrary* superseded = nullptr);
        const Animation* Find(const std::string& id, const AnimationLibrary* overrides = nullptr) const;

        struct State {
            std::map<float, float> blend;
            bool shortestPath = false;
            float OutgoingWeight(float elapsed) const;
            std::vector<std::pair<std::string, std::shared_ptr<molang::Expr>>> animations;
            std::vector<std::pair<std::string, std::shared_ptr<molang::Expr>>> transitions;
            std::vector<std::shared_ptr<molang::Expr>> onEntry, onExit;

            std::vector<ParticleCue> particles;
        };
        struct Controller {
            std::string initial = "default";
            std::map<std::string, State> states;
        };
        void LoadControllers(const std::string& text);
        const Controller* FindController(const std::string& id) const;

    private:
        std::unordered_map<std::string, Animation> animations;
        std::unordered_map<std::string, Controller> controllers;
    };

    struct ControllerPlayback {
        std::string state;
        double entered = 0;
        bool started = false;

        void Advance(const AnimationLibrary::Controller& controller, molang::Scope& scope, double now);
        void BeginPose(const AnimationLibrary::State& current, const Pose& pose);
        void FinishPose(const AnimationLibrary::State& current, Pose& pose);

    private:
        double evaluatedAt = -1;
        std::string previous;
        float outgoingWeight = 0;
        bool shortestPath = false;
        Pose base, last, outgoing;
    };

    // Nested controllers borrow the same expression scope.
    struct StateTimeGuard {
        molang::Scope& scope;
        double previous = scope.stateTime;
        ~StateTimeGuard();
    };

    void StartController(const AnimationLibrary::Controller& controller, molang::Scope& scope,
                         std::string& state, double& entered, bool& started, double now);
    bool AdvanceController(const AnimationLibrary::Controller& controller, molang::Scope& scope,
                           std::string& state, double& entered, double now);

    using BindLookup = std::function<glm::vec3(const std::string& bone)>;
    void Apply(const Animation& animation, molang::Scope& scope, float time, float weight, Pose& pose,
               const BindLookup& bindRotation = nullptr, const BindLookup& bindTranslation = nullptr);
    BindLookup RestRotationLookup(const struct Geometry* geometry);
    BindLookup DefaultTranslationLookup(const struct Geometry* geometry);
}
