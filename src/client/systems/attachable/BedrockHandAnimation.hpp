#pragma once

#include "client/systems/attachable/Animation.hpp"
#include "client/systems/attachable/HeldGrip.hpp"
#include "world/item/CrossbowState.hpp"
#include "client/systems/actor/SpearTiming.hpp"
#include <glm/mat4x4.hpp>
#include <optional>
#include <string_view>

namespace perlin::entity::bedrock {
    constexpr float kWalkDistanceScale = 0.6f;
    float WalkStep(float horizontal, bool onGround, bool sneaking);
    float CameraBobAmount(float previous, float horizontal, bool walking);
    glm::mat4 CameraBob(float distance, float amount, float pitch);
    // The walk seen by everything in the hands, and what the arm adds to it.
    glm::mat4 HandView(float distance, float amount);
    glm::vec3 ArmWalk(float distance, float strength, bool slim);
    attachable::BoneXform FirstPersonArm(float attack, float equip);
    glm::mat4 ArmTransform(float attack, float equip, bool left, bool slim);
    glm::mat4 ItemTransform(float attack, float equip, bool left);
    // A flat sprite, one block wide, in the right hand. The tip of a `rod` points forwards.
    glm::mat4 SpriteGrip(bool rod);
    glm::mat4 OffhandSpriteGrip(bool tool);
    glm::vec2 FirstPersonSwapOffsets(glm::vec2 equip, std::string_view mainItem, std::string_view offhandItem,
                                     bool blocking, bool twoHands);
    struct MapPose {
        glm::mat4 paper;
        glm::mat4 rightArm;
        glm::mat4 leftArm;
    };
    MapPose FirstPersonMapPose(float pitch, float attack, float equip, bool twoHanded, bool left, bool slim);
    glm::mat4 FirstPersonConsumeTransform(float usedTicks, float duration, float equip, float aspect,
                                          bool left);
    glm::mat4 FirstPersonGoatHornTransform(float equip, bool left);
    glm::mat4 HeavyCoreAttachmentTransform(bool left);
    // Places a sprite of one block in the hand of an arm that hangs along Y, in blocks from the shoulder.
    glm::mat4 HeldSpriteTransform(HeldGrip grip, bool left);
    // The same for a block. One that is `low`, a carpet or snow, is held a little higher.
    glm::mat4 HeldBlockTransform(bool low);
    // The shoulder that puts these on the item bone, which the pack can move apart from the arm.
    glm::mat4 ShoulderOfItemBone(const glm::mat4& itemBone, bool left);
    attachable::BoneXform BrushGrip(float usedTicks, bool left);
    glm::mat4 FirstPersonBrushTransform(float usedTicks, float attack, float equip, bool left);
    constexpr float kSpyglassScopeScale = 1.125f;
    glm::mat4 FirstPersonWrist(float attack, float equip, bool left, bool slim, float bob);
    glm::mat4 FirstPersonSpyglassTransform(float attack, float equip, bool left, bool slim, float bob);
    glm::mat4 SpyglassAttachmentTransform(bool scoped, bool left);
    bool ShieldBlocksInHand(std::string_view mainItem, std::string_view offItem, bool mainHand,
                            bool preferMain = false);
    glm::mat4 FirstPersonShieldTransform(bool mainHand, bool left, bool slim, float attack, float equip,
                                         float blockTicks, bool drawingBow, float bob);
    glm::mat4 ShieldAttachmentTransform(bool mainHand, bool left);
    glm::mat4 FirstPersonTridentTransform(float usedTicks, float attack, float equip, bool left, bool slim,
                                          bool riptide, float bob, double life);
    glm::mat4 TridentAttachmentTransform(bool raised, bool left);
    int BowFrame(float usedTicks);
    glm::mat4 FirstPersonBowTransform(float usedTicks, float attack, float equip, bool left, bool slim,
                                      float bob, double life);
    glm::mat4 BowAttachmentTransform(bool left);
    int CrossbowChargeTicks(int quickCharge);
    int CrossbowFrame(const CrossbowState& state, float usedTicks);
    // The item whose sprite the Java style shows. `usedTicks` is negative while the crossbow is not drawn.
    std::string_view JavaCrossbowItem(const CrossbowState& state, float usedTicks);
    // The server loads a drawn crossbow one round trip after the draw ends. Holding the finished draw until
    // then avoids a flash of the empty crossbow; without an answer it ends after half a second.
    bool CrossbowAwaitsLoad(const CrossbowState& state, int drawnTicks);
    struct CrossbowHandPose {
        glm::mat4 item{1.0f};
        std::optional<glm::mat4> supportArm;
    };
    CrossbowHandPose FirstPersonCrossbowPose(const CrossbowState& state, float usedTicks, float attack,
                                             float equip, bool left, bool slim, float bob, double life);
    glm::mat4 CrossbowAttachmentTransform(bool left);
    struct SpearMotion {
        glm::vec3 firstPosition{0.0f};
        glm::vec3 firstRotation{0.0f};
        glm::vec3 armRotation{0.0f};
        float firstRoll = 0.0f;
        float thirdPitch = 0.0f;
        float thirdRoll = 0.0f;
        float thirdReach = 0.0f;
    };
    struct SpearAttachmentMotion {
        attachable::BoneXform grip;
        float reach = 0.0f;
        float roll = 0.0f;
    };
    constexpr float kSpearMotionScale = 40.0f;
    SpearMotion SampleSpear(const perlin::bedrock::SpearTiming& timing, float attack, float useTicks);
    // A jab that the use interrupted fades into the raised spear.
    SpearMotion FirstPersonSpearMotion(const perlin::bedrock::SpearTiming& timing, float attack,
                                       float useTicks, bool jabInterrupted);
    float SpearRecoilOffset(float seconds);
    glm::mat4 SpearAttachmentTransform(float roll, float reach, bool left);
    glm::mat4 FirstPersonSpearTransform(const SpearMotion& motion, float equip, bool left, bool slim,
                                        float recoil, float bob);
    glm::mat4 SpearItemTransform(const SpearMotion& motion, float equip, bool left, float recoil = 0.0f);
}
