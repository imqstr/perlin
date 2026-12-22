#pragma once
#include "client/systems/entity/CrowdPose.hpp"
#include "client/systems/entity/PersonaAnimation.hpp"
#include "client/systems/attachable/Attachable.hpp"
#include "client/systems/entity/BedrockAnimation.hpp"
#include "client/systems/entity/EntityRenderer.hpp"
#include "client/systems/entity/JavaAnimation.hpp"
#include "client/systems/entity/CapePhysics.hpp"
#include "client/systems/attachable/AnimationStyle.hpp"
#include "client/systems/hand/HandAnim.hpp"
#include <deque>

namespace perlin::entity {
    struct EntityRenderer::View {
        uint64_t trackingBatch = 0;
        bool init = false;
        glm::dvec3 pos{0.0}, lastPos{0.0};
        float yaw = 0, headYaw = 0, pitch = 0;
        uint32_t moveSerial = 0, hurtSerial = 0, swingSerial = 0;
        float walkDistance = 0;
        bedrock::WalkCycle bedrockWalk;
        glm::dvec3 walkSamplePos{0.0};
        float lastFacing = 0, bodyYaw = 0, previousBodyYaw = 0;
        float limbSwing = 0, limbAmount = 0;
        float groundSpeed = 0, verticalSpeed = 0;
        PersonaAnimation personaAnimation;
        float capeFlap = 0;
        glm::dvec3 cloak{0.0}, cloakPrev{0.0}, tickPos{0.0}, tickPosPrev{0.0};
        bool limbInit = false;
        double limbAcc = 0;
        float limbSpd = 0, limbSpdPrev = 0, limbPos = 0, limbPosPrev = 0;
        float bob = 0, bobPrev = 0, walkDist = 0, walkDistPrev = 0, capeX = 6.0f, capeZ = 0.0f;
        glm::mat4 itemR{1.0f}, itemL{1.0f}, headItem{1.0f};
        std::array<bedrock::SpearAttachmentMotion, 2> spearAttachment;
        bool hasItemR = false, hasItemL = false, hasHeadItem = false;
        bool attachedItem[2] = {false, false};
        std::shared_ptr<attachable::Attachables::Instance> heldAnimation[2];
        // The shield is raised: its item renders with the Java "using_item" model (shield_blocking).
        bool blockingShield = false;
        bool fp = false;
        double usingSince = 0;
        bool wasUsing = false;
        bedrock::HeldItemUse nativeItemUse;
        hand::Swing remotePlayerSwing;
        float attackTime = 0, hurtTimer = 0, deathTime = 0;
        double born = 0, lastSeen = 0, now = 0;
        float dt = 0;
        float animTime = 0;

        float flightYaw = 0, flightPitch = 0;
        bool flightKnown = false;

        bool headingPending = false;
        bedrock::SwimBlend swimBlend;
        float swimTime = 0;
        float glideTime = 0, yawSpeed = 0, standAmount = 0, sitAmount = 0, swimAmount = 0, lieAmount = 0,
              swellAmount = 0;
        glm::vec3 glideVelocity{0};
        bedrock::ElytraAnimation elytra;
        molang::Scope scope;
        // Reuse local bone transforms only when every float input matches.
        // Parent/world transforms and animation expressions still run every frame.
        attachable::BoneMatrixMemo boneMemo;
        std::vector<std::string> localVariableNames;
        bool initialised = false;
        struct AnimStamp {
            attachable::AnimationClock clock;
            uint32_t seen = 0;

            double last = -1.0;
        };
        std::unordered_map<std::string, AnimStamp> animStart;
        uint32_t animEpoch = 0;
        std::unordered_map<std::string, attachable::ControllerPlayback> ctrl;
        // Top-level controllers by their resolved id (an AnimRoute id, stable like animRoutes):
        // skips building and hashing the "path + id" key for every controller every frame.
        // Points into ctrl, whose elements never move; cleared with ctrl and animRoutes.
        std::unordered_map<const std::string*, attachable::ControllerPlayback*> ctrlTop;
        // Short animation names (owned by the entity definition and the controllers, so their
        // addresses are stable until the assets reload, which clears every view) resolved to the
        // full id, controller and clip: RunAnimations repeated these string lookups every frame.
        struct AnimRoute {
            const std::string* id = nullptr;
            const attachable::AnimationLibrary::Controller* controller = nullptr;
            const attachable::Animation* animation = nullptr;
        };
        std::unordered_map<const std::string*, AnimRoute> animRoutes;
        const void* animRoutesDef = nullptr;
        bool animRoutesClassic = false;
        struct ServerPlayback {
            std::shared_ptr<const ServerAnimation> request;
            double started = 0;
        };
        struct ServerController {
            std::shared_ptr<const ServerAnimation> latest;
            ServerPlayback current, outgoing;
            double changed = 0;
            double evaluatedAt = -1;
            uint32_t seen = 0;

            void Transition(std::shared_ptr<const ServerAnimation> next, double now);
        };
        std::unordered_map<std::string, ServerController> serverControllers;
        int64_t serverAnimationOwner = 0;
        std::vector<EntityRenderer::Layer> cachedLayers;
        uint64_t spawnSerial = 0, cachedSkinSerial = 0;
        int cachedVariant = 0, cachedMarkVariant = 0;
        bool cachedClassic = true;
        CrowdPose crowdPose;
        bool cachedBuiltinPlayer = false;
        float cachedScale = 1.0f;
        glm::vec3 axisScale{1.0f};
        int cacheAge = 1 << 20;
        double cacheTime = -1e9;
        // Layers built on a frame worker for this frame; the draw pass consumes them.
        struct ArmorMemo {
            std::string item, geometryId, texture;
            uint64_t generation = 0;
            bool builtinPlayer = false, isPlayer = false, native = false, found = false, valid = false;
        };
        std::array<ArmorMemo, 4> armorMemo;
        uint64_t prebuiltFrame = 0;
        bool prebuiltOk = false;
        float prebuiltScale = 1.0f;
        const Entity* entity = nullptr;
        std::string tag;
        glm::mat4 armR{1.0f}, armL{1.0f};
        bool hasArmR = false, hasArmL = false;
        java::PlayerBodyClock body;
        double bodyTickAt = -1.0;
        CapeChain cape;
        bool headTickInit = false;
        float headTickPrev = 0, headTickCur = 0;
        double headTickClock = 0;
        bool classicPose = false;
        java::PlayerPose classicLimbs;
    };

}
