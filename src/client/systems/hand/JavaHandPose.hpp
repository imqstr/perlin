#pragma once
#include "client/systems/hand/ItemLook.hpp"

#include <glm/glm.hpp>

#include <optional>
#include <string_view>

namespace perlin::hand {
    struct Motion {
        float swing = 0;
        float equip = 0; // 0 when raised, 1 below the screen
        bool right = true;
        bool pointsAhead = false; // a loaded crossbow at rest
    };

    // First person. Each pose continues from the matrix `m`.
    glm::mat4 javaArm(glm::mat4 m, const Motion& motion, bool slim, float scale);
    glm::mat4 javaItem(glm::mat4 m, const Motion& motion);
    glm::mat4 javaEating(glm::mat4 m, const Motion& motion, float eatTicks);
    glm::mat4 javaDrawing(glm::mat4 m, const Motion& motion, ItemKind weapon, float ticks, float fullTicks);
    glm::mat4 javaSpearUse(glm::mat4 m, const Motion& motion, std::string_view item, float ticks);
    glm::mat4 javaSpearAttack(glm::mat4 m, bool right, float attack);

    struct Java189Use {
        std::optional<float> bowTicks, eatRemaining;
        bool swordRaised = false;
        bool swingWhileBlocking = false;
    };
    // A left hand mirrors `m` before.
    glm::mat4 java189Item(glm::mat4 m, const Motion& motion, const Java189Use& use);
    glm::mat4 java189ItemSpace(bool block);
    glm::mat4 java189Skull(glm::mat4 m, float scale);

    // Third person, after the arm's own matrix.
    glm::mat4 java189ThirdPerson(const ItemLook& look, bool block);
    glm::mat4 java189ThirdPersonSkull();
    glm::mat4 javaSpearThirdPersonUse(std::string_view item, float ticks, float swing, bool right);
    glm::mat4 javaSpearThirdPersonAttack(float swing);
}
