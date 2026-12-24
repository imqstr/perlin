#pragma once
#include "client/systems/attachable/AnimationStyle.hpp"
#include "client/systems/actor/EntityTracker.hpp"
#include "client/systems/actor/PlayerModel.hpp"

#include <cstdint>

namespace perlin::entity {
    enum class PlayerLook : uint8_t {
        Java,
        Bedrock,
        BedrockPosesOnly // the resource pack keeps the rig and the clips
    };

    inline PlayerLook ChooseLook(bool firstPerson, bool bedrockAnimations) {
        if (firstPerson ? anim::ClassicFirstPerson(bedrockAnimations)
                        : anim::ClassicThirdPerson(bedrockAnimations)) {
            return PlayerLook::Java;
        }
        return bedrockAnimations ? PlayerLook::Bedrock : PlayerLook::BedrockPosesOnly;
    }

    struct AnimationRules;

    struct AnimationSet {
        PlayerLook firstPerson = PlayerLook::Java;
        PlayerLook thirdPerson = PlayerLook::Java;
        const AnimationRules* bedrock = nullptr;
        const AnimationRules* java = nullptr;

        const AnimationRules& For(const Entity& actor) const {
            return actor.javaEdition ? *java : *bedrock;
        }
    };

    AnimationSet ChooseAnimations(PlayerModel model, bool bedrockAnimations, bool offhandParity);
}
