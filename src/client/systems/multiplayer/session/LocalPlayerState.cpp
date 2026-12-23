#include "client/systems/multiplayer/session/LocalPlayerState.hpp"

namespace perlin::session {

    float LocalPlayerState::MovementSpeedAttribute() const {
        const auto it = ownAttributes.find("minecraft:movement");
        return it == ownAttributes.end() ? 0.1f : it->second;
    }

    MovementAttributeState LocalPlayerState::CaptureMovementAttribute() const {
        return movementState;
    }

    std::array<bool, 4> LocalPlayerState::MovementAttributePresence() const {
        return {ownAttributes.contains("minecraft:movement"),
                ownAttributes.contains("minecraft:underwater_movement"),
                ownAttributes.contains("minecraft:lava_movement"),
                ownAttributes.contains("minecraft:air_drag_modifier")};
    }

    std::optional<proto::PlayerAttributesEntry> LocalPlayerState::MovementAttribute() const {
        return movementAttribute;
    }

    bool LocalPlayerState::ServerSprinting() const {
        return (ownFlagWords[0] & proto::FlagsMetadataFlags1::Sprinting) != 0;
    }

    bool LocalPlayerState::ServerSwimming() const {
        return (ownFlagWords[0] & proto::FlagsMetadataFlags1::Swimming) != 0;
    }

    std::array<float, 2> LocalPlayerState::ActorSize() const {
        return {ownWidth * ownScale, ownHeight * ownScale};
    }

    float LocalPlayerState::Scale() const {
        return ownScale;
    }

    float LocalPlayerState::UnderwaterMovementSpeedAttribute() const {
        const auto it = ownAttributes.find("minecraft:underwater_movement");
        return it == ownAttributes.end() ? 0.02f : it->second;
    }

    float LocalPlayerState::LavaMovementSpeedAttribute() const {
        const auto it = ownAttributes.find("minecraft:lava_movement");
        return it == ownAttributes.end() ? 0.02f : it->second;
    }

    std::optional<float> LocalPlayerState::AirDragAttribute() const {
        const auto it = ownAttributes.find("minecraft:air_drag_modifier");
        return it == ownAttributes.end() ? std::nullopt : std::optional<float>(it->second);
    }

    bool LocalPlayerState::MayFly() const {
        return mayFly;
    }

    bool LocalPlayerState::Instabuild() const {
        return instabuild;
    }

    bool LocalPlayerState::MayMine() const {
        return mayMine;
    }

    bool LocalPlayerState::IsFlying() const {
        return isFlying;
    }

    uint32_t LocalPlayerState::AbilitiesSeq() const {
        return abilitiesSeq;
    }

    bool LocalPlayerState::Invisible() const {
        return (ownFlagWords[0] & (1ull << 5)) != 0;
    }

    bool LocalPlayerState::Sleeping() const {
        return (ownFlagWords[1] & proto::FlagsMetadataFlags2::Sleeping) != 0 || (ownPlayerFlags & 2) != 0;
    }

    std::optional<glm::ivec3> LocalPlayerState::BedPosition() const {
        return ownBedPosition;
    }

    void LocalPlayerState::WakeUp() {
        ownFlagWords[1] &= ~proto::FlagsMetadataFlags2::Sleeping;
        ownPlayerFlags &= ~int64_t{2};
        ownBedPosition.reset();
    }

    bool LocalPlayerState::ServerGliding() const {
        return ((ownFlagWords[0] >> 32) & 1ull) != 0;
    }

    bool LocalPlayerState::PushTowardsClosestSpace() const {
        return (ownFlagWords[1] & proto::FlagsMetadataFlags2::PushTowardsClosestSpace) != 0;
    }

    std::array<uint64_t, 2> LocalPlayerState::ActorFlags() const {
        auto flags = ownFlagWords;
        if (!ownFlagWordsKnown[0])
            flags[0] |= proto::FlagsMetadataFlags1::AffectedByGravity;
        return flags;
    }

    float LocalPlayerState::FlySpeed() const {
        return flySpeed;
    }

    float LocalPlayerState::VFlySpeed() const {
        return vFlySpeed;
    }

    float LocalPlayerState::WalkSpeed() const {
        return walkSpeed;
    }

    bool LocalPlayerState::DeathPending() const {
        return deathPending;
    }

    std::string LocalPlayerState::DeathCause() const {
        return deathCause;
    }

    uint32_t LocalPlayerState::HurtCount() const {
        return hurtCounter;
    }

    HurtSource LocalPlayerState::LatestHurtSource() const {
        return hurtSource;
    }

    uint32_t LocalPlayerState::InputLocks() const {
        return inputLocks;
    }

    bool LocalPlayerState::IsImmobile() const {
        return immobile;
    }

    std::string LocalPlayerState::NameTag() const {
        return ownNameTag;
    }

    void LocalPlayerState::ResetAbilities() {
        mayFly = false;
        noClip = false;
        instabuild = false;
        isFlying = false;
        mayMine = true;
        flySpeed = 0.05f;
        vFlySpeed = 1.0f;
        walkSpeed = 0.1f;
        ++abilitiesSeq;
    }

    void LocalPlayerState::ResetAttributes() {
        ownFlagWords = {};
        ownFlagWordsKnown = {};
        ownPlayerFlags = 0;
        ownBedPosition.reset();
        inputLocks = 0;
        immobile = false;
        ownAttributes.clear();
        movementAttribute.reset();
        movementState = {};
        pendingAttributeUpdates.clear();
        freezeUpdates.clear();
        movementFlagUpdates.clear();
        ownScale = 1.0f;
        ownWidth = 0.6f;
        ownHeight = 1.8f;
        ownNameTag.clear();
    }
}
