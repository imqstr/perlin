#pragma once

#include "client/systems/attachable/BedrockHandAnimation.hpp"
#include "client/systems/entity/EntityQuery.hpp"
#include <array>
#include <vector>

namespace perlin::attachable {
    struct Quad;
}

namespace perlin {
    struct CameraPose;
}

namespace perlin::entity::bedrock {
    float RiderRootYOffset(std::string_view mountType);
    bool UsePlayerPose(bool standardRig, bool firstPerson, bool bedrockAnimations);
    bool RemoteUseOffhand(const Entity& player);
    // Held items placed by the renderer's own Bedrock transforms, not by an attachable.
    bool DrawnFromHand(const std::string& item);

    struct HeldItemUse {
        float ticks = -1.0f;
        bool offhand = false;

        float TicksFor(bool mainHand) const {
            return mainHand != offhand ? ticks : -1.0f;
        }
    };

    // The scope takes over the memory of the table.
    molang::Scope PlayerRenderScope(const QueryContext& context, float attackTime, bool paperDoll,
                                    molang::VariableTable memory = {});
    float CapeFlapAmount(glm::vec3 lag, float bodyYaw);
    struct FlightRotation {
        float pitch = 0;
        float bank = 0;
    };
    // The walk cycle is divided by this in flight, from the velocity in blocks per tick.
    float GlidingSpeed(glm::vec3 velocity);
    FlightRotation GlidingRotation(float seconds, float pitch, float yaw, glm::vec2 velocity);

    enum class ElytraMode { Resting, Gliding, Sneaking, Sleeping, Swimming };
    attachable::BoneXform ElytraWingPose(ElytraMode mode, glm::vec2 speed, float swimAmount);

    struct ElytraAnimation {
        attachable::BoneXform Sample(const QueryContext& context, glm::vec2 speed);

    private:
        ElytraMode mode = ElytraMode::Resting, previous = ElytraMode::Resting;
        float fade = 0;
        double sampled = -1;
    };

    glm::dvec3 SleepingAnchor(glm::ivec3 bedHead, bool strawBed);
    CameraPose SleepingCamera(glm::ivec3 bedHead, int direction, bool strawBed, float seconds);
    float SleepingFade(float seconds);
    // Every model stands an eighth of a pixel above the ground.
    inline constexpr float kModelLift = 0.125f;
    glm::mat4 RiptideTransform(float pitch, double lifeTicks);
    std::vector<attachable::Quad> RiptideEffect(double lifeTicks);
    struct SwimBlend {
        void Reset(const Entity& entity);
        void Tick(const Entity& entity);
        float Sample(float partialTick) const;

    private:
        float previous = 0;
        float current = 0;
    };

    void HoldCrossbow(attachable::Pose& pose, const QueryContext& c, bool leftHanded);
    // Both fill the empty pose they are given, which keeps its memory.
    attachable::Pose PlayerPose(const QueryContext& context, float attack, bool leftHanded,
                                bool offhandSwing = false,
                                std::array<SpearAttachmentMotion, 2>* spearMotion = nullptr,
                                attachable::Pose pose = {});
    // The Bedrock look for a player of a Java server, which reports less than a Bedrock one.
    attachable::Pose JavaPlayerPose(const QueryContext& context, float attack, bool leftHanded,
                                    bool offhandSwing = false, attachable::Pose pose = {});

    void BlendEmote(attachable::Pose& pose, const emotes::Pose& emote);

    struct WalkSample {
        float distance = 0;
        float speed = 0;
    };

    // Where the head points relative to the torso.
    float LookYaw(const QueryContext& context);
    float PlayerBodyYaw(float body, float facing, glm::vec2 movement, bool swinging);

    class WalkCycle {
    public:
        void Tick(const Entity& entity, float horizontal, float bodyTurn, bool hurt);
        WalkSample Sample(float partialTick) const;

    private:
        float distance = 0;
        float speed = 0;
        float previousSpeed = 0;
    };

    // The torso and the stride of a player, which advance with the ticks of the game.
    class PlayerGait {
    public:
        void Reset(glm::dvec3 at, float facing);
        void Tick(const Entity& entity, glm::dvec3 at, float facing, bool swinging, bool hurt);
        // Turns the torso at once.
        void Face(float yaw) {
            bodyYaw = previousBodyYaw = yaw;
        }
        float BodyYaw(float partialTick) const;
        WalkSample Walk(float partialTick) const {
            return walk.Sample(partialTick);
        }

    private:
        WalkCycle walk;
        glm::dvec3 position{0.0};
        float bodyYaw = 0;
        float previousBodyYaw = 0;
    };
}
