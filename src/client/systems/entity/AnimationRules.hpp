#pragma once
#include "client/systems/entity/BedrockAnimation.hpp"
#include "client/systems/entity/JavaAnimation.hpp"

#include <array>
#include <optional>
#include <string>
#include <string_view>

namespace perlin::entity {
    // Progress of the item the local player is using, from the first-person hands. Negative while idle.
    struct OwnItemUse {
        float rangedTicks = -1.0f, consumeTicks = -1.0f;
        bool scoping = false;
        std::string_view item;
    };

    // What the actors of one version do differently.
    struct AnimationRules {
        bool java = false;
        bool leftHandedPlayers = true;
        bool offhandParity = false;
        void (*aimProjectile)(const Entity& projectile, float partial, std::optional<glm::vec2>& angles);
        bool (*remoteUsesOffhand)(const Entity& player);
        std::optional<float> (*ownUseTicks)(const std::string& item, const OwnItemUse& use);
        bool (*blocking)(const QueryContext& c);
        java::ArmPose (*armPose)(const QueryContext& c, bool offhand);
        java::PlayerPose (*javaPose)(const java::PlayerState& state);
        attachable::Pose (*bedrockPose)(const QueryContext& c, float attack, bool leftHanded,
                                        bool offhandSwing,
                                        std::array<bedrock::SpearAttachmentMotion, 2>* spearMotion,
                                        attachable::Pose pose);
    };

    java::PlayerPose JavaLookPose(const AnimationRules& rules, const QueryContext& c, float age, float attack,
                                  bool leftHanded);
}
