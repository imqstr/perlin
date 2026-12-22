#pragma once

#include "client/systems/model/EntityTracker.hpp"

namespace perlin::entity {
    // Network slots are main/offhand. Pose attachments and fallback drawing
    // must use the same physical arm for the item and its appearance.
    struct HeldItemView {
        const Entity& actor;
        bool leftMain;

        const std::string& RightName() const {
            return leftMain ? actor.offHand : actor.mainHand;
        }
        const std::string& LeftName() const {
            return leftMain ? actor.mainHand : actor.offHand;
        }
        int RightAux() const {
            return leftMain ? actor.offHandAux : actor.mainHandAux;
        }
        int LeftAux() const {
            return leftMain ? actor.mainHandAux : actor.offHandAux;
        }
        const std::string& RightHeadTexture() const {
            return leftMain ? actor.offHandHeadTexture : actor.mainHandHeadTexture;
        }
        const std::string& LeftHeadTexture() const {
            return leftMain ? actor.mainHandHeadTexture : actor.offHandHeadTexture;
        }
    };
}
