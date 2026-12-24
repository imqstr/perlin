#include "client/systems/multiplayer/session/LocalPlayerState.hpp"
#include "world/level/GameMode.hpp"
#include "world/movement/StatusEffect.hpp"

#include <cmath>
#include <utility>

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
        const bool dead = vitals.known && vitals.health <= 0.0f;
        return immobile || dead;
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
        bodySizeUpdates.clear();
        ownScale = 1.0f;
        ownWidth = 0.6f;
        ownHeight = 1.8f;
        ownNameTag.clear();
    }

    void LocalPlayerState::ResetEffects() {
        activeEffects.clear();
        pendingMovementEffects.clear();
        pendingEffectUpdates.clear();
    }

    void LocalPlayerState::Reset() {
        ResetAbilities();
        ResetAttributes();
        chargedItemUseReset = false;
        serverUsingItem = false;
        serverStoppedUsingItem = false;
    }

    Vitals LocalPlayerState::VitalsAt(uint64_t tick) const {
        Vitals current = vitals;
        current.regeneration = current.hungerEffect = current.poison = current.wither = false;
        for (const ActiveEffect& effect : activeEffects) {
            if (physics::bds::StatusEffectTicksAt(effect.duration, effect.appliedTick, tick) == 0)
                continue;
            switch (effect.id) {
            case 10:
                current.regeneration = true;
                break;
            case 17:
                current.hungerEffect = true;
                break;
            case 19:
                current.poison = true;
                break;
            case 20:
                current.wither = true;
                break;
            default:
                break;
            }
        }
        return current;
    }

    std::vector<EffectState> LocalPlayerState::EffectsAt(uint64_t tick) const {
        std::vector<EffectState> out;
        for (const ActiveEffect& e : activeEffects) {
            EffectState s;
            s.id = e.id;
            s.amplifier = e.amplifier;
            s.ambient = e.ambient;
            s.particles = e.particles;
            s.ticks = physics::bds::StatusEffectTicksAt(e.duration, e.appliedTick, tick);
            if (s.ticks == 0 && !e.serverEnds)
                continue;
            out.push_back(s);
        }
        return out;
    }

    bool LocalPlayerState::IsMovementAttribute(std::string_view name) {
        return name == "minecraft:movement" || name == "minecraft:underwater_movement" ||
               name == "minecraft:lava_movement" || name == "minecraft:air_drag_modifier";
    }

    void LocalPlayerState::ApplyAttributeUpdate(const AttributeUpdate& update) {
        for (const proto::PlayerAttributesEntry& entry : update.attributes) {
            if (!IsMovementAttribute(entry.name))
                continue;
            ownAttributes[entry.name] = entry.current;
            if (entry.name == "minecraft:movement") {
                movementAttribute = entry;
                movementState.Apply(entry, update.effects);
            }
        }
    }

    std::vector<EffectUpdate> LocalPlayerState::TakeEffectUpdates() {
        return std::exchange(pendingEffectUpdates, {});
    }

    std::vector<ServerMovementEffect> LocalPlayerState::TakeMovementEffects() {
        return std::exchange(pendingMovementEffects, {});
    }

    std::vector<AttributeUpdate> LocalPlayerState::TakeAttributeUpdates() {
        return std::exchange(pendingAttributeUpdates, {});
    }

    std::vector<FreezeUpdate> LocalPlayerState::TakeFreezeUpdates() {
        return std::exchange(freezeUpdates, {});
    }

    std::vector<MovementFlagUpdate> LocalPlayerState::TakeMovementFlagUpdates() {
        return std::exchange(movementFlagUpdates, {});
    }

    std::vector<BodySizeUpdate> LocalPlayerState::TakeBodySizeUpdates() {
        return std::exchange(bodySizeUpdates, {});
    }

    bool LocalPlayerState::TakeChargedItemUseReset() {
        return std::exchange(chargedItemUseReset, false);
    }

    bool LocalPlayerState::TakeServerStoppedUsingItem() {
        return std::exchange(serverStoppedUsingItem, false);
    }

    void LocalPlayerState::ApplyGameTypeAbilities(int worldGameType) {
        using Mode = GameMode;
        const auto player = static_cast<Mode>(gameType);
        const auto type = player == Mode::InheritWorld ? static_cast<Mode>(worldGameType) : player;
        if (type == Mode::Creative) {
            mayFly = true;
            instabuild = true;
            noClip = false;
        } else if (type == Mode::Survival || type == Mode::Adventure) {
            mayFly = false;
            instabuild = false;
            isFlying = false;
            noClip = false;
        }
    }

    void LocalPlayerState::NoteHurt() {
        const auto now = std::chrono::steady_clock::now();
        lastHurtAt = now;
        const bool recentKnock =
            knockAt.time_since_epoch().count() != 0 && now - knockAt < std::chrono::milliseconds(150);
        hurtSource.known = recentKnock;
        hurtSource.dx = recentKnock ? -knockX : 0.0f;
        hurtSource.dz = recentKnock ? -knockZ : 0.0f;
        hurtSource.serial++;
        hurtCounter++;
    }

    void LocalPlayerState::NoteKnockback(float vx, float vz) {
        if (std::hypot(vx, vz) <= 1.0e-6f)
            return;
        const auto now = std::chrono::steady_clock::now();
        knockX = vx;
        knockZ = vz;
        knockAt = now;
        if (lastHurtAt.time_since_epoch().count() != 0 && now - lastHurtAt < std::chrono::milliseconds(150)) {
            hurtSource.known = true;
            hurtSource.dx = -vx;
            hurtSource.dz = -vz;
            hurtSource.serial++;
        }
    }
}
