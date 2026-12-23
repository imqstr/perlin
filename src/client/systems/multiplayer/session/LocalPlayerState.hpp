#pragma once
#include "client/systems/multiplayer/session/MovementAttribute.hpp"
#include "client/systems/multiplayer/session/Views.hpp"
#include <array>
#include <chrono>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace perlin::session {
    struct LocalPlayerState {
        float MovementSpeedAttribute() const;
        MovementAttributeState CaptureMovementAttribute() const;
        std::array<bool, 4> MovementAttributePresence() const;
        std::optional<proto::PlayerAttributesEntry> MovementAttribute() const;
        bool ServerSprinting() const;
        bool ServerSwimming() const;
        std::array<float, 2> ActorSize() const;
        float Scale() const;
        float UnderwaterMovementSpeedAttribute() const;
        float LavaMovementSpeedAttribute() const;
        std::optional<float> AirDragAttribute() const;
        bool MayFly() const;
        bool Instabuild() const;
        bool MayMine() const;
        bool IsFlying() const;
        uint32_t AbilitiesSeq() const;
        bool Invisible() const;
        bool Sleeping() const;
        std::optional<glm::ivec3> BedPosition() const;
        void WakeUp();
        bool ServerGliding() const;
        bool PushTowardsClosestSpace() const;
        std::array<uint64_t, 2> ActorFlags() const;
        float FlySpeed() const;
        float VFlySpeed() const;
        float WalkSpeed() const;
        bool DeathPending() const;
        std::string DeathCause() const;
        uint32_t HurtCount() const;
        HurtSource LatestHurtSource() const;
        uint32_t InputLocks() const;
        bool IsImmobile() const;
        std::string NameTag() const;

        // The effects that still run at that tick of the player's movement.
        std::vector<EffectState> EffectsAt(uint64_t tick) const;
        Vitals VitalsAt(uint64_t tick) const;

        static bool IsMovementAttribute(std::string_view name);
        void ApplyAttributeUpdate(const AttributeUpdate& update);
        void ApplyGameTypeAbilities(int worldGameType);
        void NoteHurt();
        void NoteKnockback(float vx, float vz);

        std::vector<EffectUpdate> TakeEffectUpdates();
        std::vector<ServerMovementEffect> TakeMovementEffects();
        std::vector<AttributeUpdate> TakeAttributeUpdates();
        std::vector<FreezeUpdate> TakeFreezeUpdates();
        std::vector<MovementFlagUpdate> TakeMovementFlagUpdates();
        bool TakeChargedItemUseReset();
        bool TakeServerStoppedUsingItem();

        void Reset();
        void ResetEffects();
        void ResetAbilities();
        void ResetAttributes();

        uint32_t inputLocks = 0;
        bool immobile = false;

        std::string deathCause;
        bool deathPending = false;

        std::map<std::string, float> ownAttributes;
        std::array<uint64_t, 2> ownFlagWords{};
        std::array<bool, 2> ownFlagWordsKnown{};
        std::optional<proto::PlayerAttributesEntry> movementAttribute;
        MovementAttributeState movementState;
        std::vector<AttributeUpdate> pendingAttributeUpdates;
        std::vector<FreezeUpdate> freezeUpdates;
        std::vector<MovementFlagUpdate> movementFlagUpdates;

        int64_t ownPlayerFlags = 0;
        std::optional<glm::ivec3> ownBedPosition;
        float ownScale = 1.0f, ownWidth = 0.6f, ownHeight = 1.8f;
        int predictionSyncCountdown = -1;

        bool mayFly = false;
        bool noClip = false;
        bool instabuild = false;
        bool mayMine = true;
        bool chargedItemUseReset = false;
        bool serverUsingItem = false;
        bool serverStoppedUsingItem = false;
        int gameType = 0;
        bool isFlying = false;
        uint32_t abilitiesSeq = 0;
        float flySpeed = 0.05f;
        float vFlySpeed = 1.0f;
        float walkSpeed = 0.1f;

        uint32_t hurtCounter = 0;
        float lastHealth = -1.0f;
        std::chrono::steady_clock::time_point lastHurtAt;

        HurtSource hurtSource;
        float knockX = 0, knockZ = 0;
        std::chrono::steady_clock::time_point knockAt;

        Vitals vitals;

        std::string ownNameTag;

        struct ActiveEffect {
            int id = 0;
            int amplifier = 0;
            int32_t duration = 0;
            uint64_t appliedTick = 0;
            bool ambient = false, particles = true;
            // The effect stays after its time until the server removes it.
            bool serverEnds = false;
        };
        std::vector<ActiveEffect> activeEffects;
        std::vector<EffectUpdate> pendingEffectUpdates;
        std::vector<ServerMovementEffect> pendingMovementEffects;
    };
}
