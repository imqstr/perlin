#pragma once
#include "client/systems/actor/Molang.hpp"
#include "util/JsonValue.hpp"

#include <glm/glm.hpp>

#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace perlin::attachable {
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
        // "this" of the next key already holds the share of the key before it.
        glm::vec3 Eval(molang::Scope& scope, float time, float weight = 0.0f) const;
    };

    struct AxisTurn {
        int axis = 0;
        std::shared_ptr<molang::Expr> degrees;
    };

    struct BoneAnimation {
        Channel rotation, position, scale;
        // "rotation": [{"y": ...}, {"x": ...}] turns around one axis after the other.
        std::vector<AxisTurn> turns;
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
        std::shared_ptr<molang::Expr> startDelay;
        std::map<std::string, BoneAnimation> bones;

        std::vector<std::pair<float, ParticleCue>> particles;
    };

    struct ClipPlayback {
        double time = 0;
        std::optional<double> delay;
        // Played through at least once, also when it loops.
        bool finished = false;

        // The time to show. Nothing while the clip waits and after a clip without loop has ended.
        std::optional<double> Advance(const Animation& animation, molang::Scope& scope, double delta,
                                      double& animTime);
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

    struct StateTimeGuard {
        molang::Scope& scope;
        double previous = scope.stateTime;
        ~StateTimeGuard();
    };

    using BindLookup = std::function<glm::vec3(const std::string& bone)>;

    // What a short name of an actor stands for.
    struct Playable {
        const Animation* animation = nullptr;
        const AnimationLibrary::Controller* controller = nullptr;
    };

    // Shared by all animations of one actor in one frame. A frame that is evaluated again has no delta.
    struct PlaybackFrame {
        molang::Scope& scope;
        double delta;
        double& animTime;
        bool &allFinished, &anyFinished;
        std::function<Playable(const std::string& shortName)> find;
        std::function<void(const ParticleCue& cue)> fire;
        BindLookup bindRotation, bindTranslation;
    };

    // One animation or controller as it plays on one actor. Every state keeps its own playbacks.
    class Playback {
    public:
        void Play(const Playable& playable, PlaybackFrame& frame, float weight, Pose& pose, int depth = 0);
        void Restart();
        // Goes to a state of the controller, or starts it again.
        void Enter(const AnimationLibrary::Controller& controller, const std::string& next,
                   PlaybackFrame& frame);
        bool Finished() const {
            return finished;
        }
        const std::string& State() const {
            return state;
        }
        // Whether the state before still shows.
        bool Fades() const {
            return !previous.empty();
        }

    private:
        struct StatePlayback {
            double time = 0;
            bool finished = false;
            std::vector<Playback> children;
            void Restart();
        };

        void PlayClip(const Animation& animation, PlaybackFrame& frame, float weight, Pose& pose);
        void PlayController(const AnimationLibrary::Controller& controller, PlaybackFrame& frame,
                            float weight, Pose& pose, int depth);
        static void PlayState(const AnimationLibrary::State& definition, StatePlayback& running,
                              PlaybackFrame& frame, float weight, Pose& pose, int depth);
        void AdvanceState(const AnimationLibrary::Controller& controller, PlaybackFrame& frame);

        bool finished = false;
        ClipPlayback clip;
        double fired = -1;
        std::string state, previous;
        double fade = 0;
        std::map<std::string, StatePlayback> states;
    };

    void Apply(const Animation& animation, molang::Scope& scope, float time, float weight, Pose& pose,
               const BindLookup& bindRotation = nullptr, const BindLookup& bindTranslation = nullptr);
    BindLookup RestRotationLookup(const struct Geometry* geometry);
    BindLookup DefaultTranslationLookup(const struct Geometry* geometry);
}
