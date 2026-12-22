#include "client/systems/multiplayer/GameSession.hpp"
#include "world/movement/PlayerPhysics.hpp"
#include "world/movement/PerlinStatusEffect.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <mutex>
#include <string_view>

namespace perlin {
    using namespace proto;

    bool GameSession::CanPlayEmotes() const {
        return !IsJava() && GetState() == State::InGame && !IsReplay() && !Transferring();
    }

    void GameSession::PlayEmote(emotes::Id id) {
        if (CanPlayEmotes() && entities.StartLocalEmote(id))
            bedrockPlayer.SendEmote(id);
    }

    void GameSession::ResetPlayerState() {
        ResetLocalPlayer();
        connectionState.shieldItemId = -1;
        ResetServerGui();
        cameraEffects.Reset();
        {
            std::lock_guard locatorLock(serverUi.locatorMutex);
            serverUi.locatorWaypoints.clear();
            serverUi.trackedPlayerLocations.clear();
        }
        {
            std::lock_guard lock(worldState.settingsMutex);
            worldState.screenAnimation = {};
        }
        std::lock_guard lock(statusMutex);
        inventoryState.ResetRevisions();
        playerState.vitals = Vitals{};
        ResetActiveEffectsLocked();
        inventoryState.itemCooldowns.Clear();
        inventoryState.itemCooldownDefinitions.clear();
        inventory = InventoryView{};
        inventoryState.ResetContainerStateLocked();
        for (ItemV4& raw : inventoryState.inventoryRaw)
            raw = ItemV4{};
        for (ItemV4& raw : inventoryState.extraRaw)
            raw = ItemV4{};
        inventoryState.ForgetInventoryRequestsLocked(false);
        motionState.ridingUid = 0;
        playerState.immobile = false;
        inventoryState.recipes.clear();
        ResetCreativeCatalogLocked();
        inventoryState.craftedRecipe = -1;
        serverUi.titleText = TitleText{};
    }

    GameSession::Vitals GameSession::GetVitals() const {
        std::lock_guard lock(statusMutex);
        Vitals current = playerState.vitals;
        current.regeneration = current.hungerEffect = current.poison = current.wither = false;
        const uint64_t now = motionState.LastAuthTick();
        for (const ActiveEffect& effect : playerState.activeEffects) {
            if (physics::bds::StatusEffectTicksAt(effect.duration, effect.appliedTick, now) == 0)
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

    std::vector<GameSession::ServerMovementEffect> GameSession::TakeMovementEffects() {
        std::lock_guard lock(statusMutex);
        std::vector<ServerMovementEffect> effects;
        effects.swap(playerState.pendingMovementEffects);
        return effects;
    }

    std::vector<GameSession::EffectUpdate> GameSession::TakeEffectUpdates() {
        std::lock_guard lock(statusMutex);
        std::vector<EffectUpdate> updates;
        updates.swap(playerState.pendingEffectUpdates);
        return updates;
    }

    namespace {
        std::vector<physics::AttributeModifierValue>
        ModifierValues(const std::vector<PlayerAttributesEntryModifiersEntry>& modifiers) {
            std::vector<physics::AttributeModifierValue> values;
            values.reserve(modifiers.size());
            for (const auto& m : modifiers)
                values.push_back({m.amount, m.operation, m.operand});
            return values;
        }

        bool IsSprintModifier(const PlayerAttributesEntryModifiersEntry& m) {
            static constexpr std::string_view kSprintUuid = "d208fc00-42aa-4aad-9276-d5446530de43";
            if (m.id.size() != kSprintUuid.size() || m.name != "Sprinting speed boost" || m.operation != 2 ||
                m.operand != 2)
                return false;
            for (size_t i = 0; i < kSprintUuid.size(); ++i)
                if (std::tolower(static_cast<unsigned char>(m.id[i])) != kSprintUuid[i])
                    return false;
            return true;
        }

        int SpeedEffectLevel(std::span<const GameSession::EffectState> effects,
                             const physics::bds::EffectSpeedModifier& modifier) {
            const auto effect = std::ranges::find(effects, modifier.effectId, &GameSession::EffectState::id);
            return effect == effects.end() ? 0 : effect->amplifier + 1;
        }

        void MatchEffectsInMovementDefault(GameSession::MovementAttributeState& state, float currentDefault,
                                           std::span<const GameSession::EffectState> effects) {
            if (!state.pendingDefaultFrames)
                return;
            auto speedEffects = state.speedEffects;
            float expected = state.previousDefault;
            for (size_t i = 0; i < speedEffects.size(); ++i) {
                const auto& modifier = physics::bds::kEffectSpeedModifiers[i];
                const int level = SpeedEffectLevel(effects, modifier);
                if (level > 0 && speedEffects[i].level == 0) {
                    expected *= 1.0f + modifier.amountPerLevel * static_cast<float>(level);
                    speedEffects[i].level = level;
                }
            }
            if (expected != state.previousDefault) {
                if (std::nextafter(expected, currentDefault) == currentDefault)
                    state.speedEffects = speedEffects;
                state.pendingDefaultFrames = 0;
            }
        }
    }

    void GameSession::ApplyAttributeUpdate(const AttributeUpdate& update) {
        const auto effects = GetEffects();
        std::lock_guard lock(playerState.attrMutex);
        for (const PlayerAttributesEntry& entry : update.attributes) {
            if (!IsMovementAttribute(entry.name))
                continue;
            playerState.ownAttributes[entry.name] = entry.current;
            if (entry.name == "minecraft:movement") {
                playerState.movementAttribute = entry;
                ApplyMovementAttribute(playerState.movementState, entry, effects);
            }
        }
    }

    float GameSession::PredictedMovementSpeed(bool sprinting, std::optional<float> freezeStrength,
                                              std::span<const EffectState> effects) {
        std::lock_guard lock(playerState.attrMutex);
        return PredictedMovementSpeed(playerState.movementState, sprinting, freezeStrength, effects);
    }

    float GameSession::PredictedMovementSpeed(bool sprinting, std::optional<float> freezeStrength,
                                              MovementAttributeState& snapshot,
                                              std::span<const EffectState> effects) {
        std::lock_guard lock(playerState.attrMutex);
        const float result =
            PredictedMovementSpeed(playerState.movementState, sprinting, freezeStrength, effects);
        snapshot = playerState.movementState;
        return result;
    }

    void GameSession::ApplyMovementAttribute(MovementAttributeState& state,
                                             const PlayerAttributesEntry& entry,
                                             std::span<const EffectState> activeEffects) {
        // An adjusted default and its effect can straddle a movement tick. Keep the
        // old base through the next prediction only. Repeated snapshots do not extend it.
        if (!state.known || !entry.modifiers.empty() || entry.current != entry.default_) {
            state.pendingDefaultFrames = 0;
        } else if (entry.default_ != state.base[2]) {
            state.previousDefault = state.base[2];
            state.pendingDefaultFrames = 2;
        }
        MatchEffectsInMovementDefault(state, entry.default_, activeEffects);
        const auto sprint = std::ranges::find_if(state.modifiers, IsSprintModifier);
        const auto previousSprint =
            sprint == state.modifiers.end() ? std::nullopt : std::make_optional(*sprint);
        state.known = true;
        state.modifiers = entry.modifiers;
        for (auto& effect : state.speedEffects)
            effect.owned = false;
        const float baseMin = std::fmin(entry.defaultMax, entry.defaultMin);
        state.base = {baseMin, entry.defaultMax,
                      entry.defaultMax < entry.default_ ? entry.defaultMax
                                                        : std::fmax(entry.default_, baseMin)};
        state.limits = {std::fmin(entry.max, entry.min), entry.max};
        state.value = physics::ClampAttribute(entry.current, state.limits[0], state.limits[1],
                                              ModifierValues(state.modifiers));

        const bool hasSpeedEffect = std::ranges::any_of(state.speedEffects, [](const auto& effect) {
            return effect.level > 0;
        });
        if (state.value == state.base[2] || !hasSpeedEffect)
            return;

        // Some servers send the final speed and the unmodified default, with
        // the effect modifier absent. Preserve the effect across a subsequent
        // sprint recalculation when it accounts for the received speed.
        auto modifiers = state.modifiers;
        auto effects = state.speedEffects;
        bool restored = false;
        for (size_t i = 0; i < effects.size(); ++i) {
            effects[i].level = 0;
            restored |= effects[i].Sync(modifiers, physics::bds::kEffectSpeedModifiers[i],
                                        state.speedEffects[i].level);
        }
        if (!restored)
            return;

        const auto matchesSnapshot = [&] {
            auto limits = state.limits;
            const float recomputed =
                physics::RecalculateAttribute(state.base, ModifierValues(modifiers), state.base[2], limits);
            return std::nextafter(recomputed, state.value) == state.value;
        };
        bool matches = matchesSnapshot();
        if (!matches && previousSprint && std::ranges::none_of(modifiers, IsSprintModifier)) {
            // A sprint acknowledgement can include both bonuses in the
            // current value while still omitting both from the modifier list.
            modifiers.push_back(*previousSprint);
            matches = matchesSnapshot();
        }
        if (matches) {
            state.modifiers = std::move(modifiers);
            state.speedEffects = effects;
        }
    }

    float GameSession::PredictedMovementSpeed(MovementAttributeState& state, bool sprinting,
                                              std::optional<float> freezeStrength,
                                              std::span<const EffectState> effects) {

        std::optional<float> freeze;
        if (freezeStrength && std::fabs(*freezeStrength) > 0.00000011920929f)
            freeze = *freezeStrength * -0.05f;
        if (!state.known) {
            const float factor = 0.3f + 1.0f;
            float value = freeze ? *freeze + 0.1f : 0.1f;
            for (const auto& modifier : physics::bds::kEffectSpeedModifiers)
                if (const int level = SpeedEffectLevel(effects, modifier))
                    value *= modifier.amountPerLevel * static_cast<float>(level) + 1.0f;
            return sprinting ? factor * value : value;
        }

        const auto withFreeze = [&](float value) {
            if (!freezeStrength)
                return value;
            const auto isFreeze = [](const PlayerAttributesEntryModifiersEntry& m) {
                return m.name == "Freeze effect";
            };
            std::optional<float> sent;
            for (const auto& m : state.modifiers)
                if (isFreeze(m))
                    sent = m.amount;
            if (sent == freeze)
                return value;
            std::vector<PlayerAttributesEntryModifiersEntry> modifiers = state.modifiers;
            std::erase_if(modifiers, isFreeze);
            auto values = ModifierValues(modifiers);
            if (freeze)
                values.push_back({*freeze, 0, 2});
            std::array<float, 2> limits = state.limits;
            return physics::RecalculateAttribute(state.base, values, value, limits);
        };
        if (state.pendingDefaultFrames) {
            MatchEffectsInMovementDefault(state, state.base[2], effects);
            if (state.pendingDefaultFrames)
                --state.pendingDefaultFrames;
        }
        bool effectsChanged = false;
        for (size_t i = 0; i < physics::bds::kEffectSpeedModifiers.size(); ++i) {
            const auto& modifier = physics::bds::kEffectSpeedModifiers[i];
            effectsChanged |=
                state.speedEffects[i].Sync(state.modifiers, modifier, SpeedEffectLevel(effects, modifier));
        }
        const bool present = std::ranges::any_of(state.modifiers, IsSprintModifier);
        if (sprinting == present && !effectsChanged)
            return withFreeze(state.value);
        if (sprinting && !present) {
            PlayerAttributesEntryModifiersEntry boost;
            boost.id = "d208fc00-42aa-4aad-9276-d5446530de43";
            boost.name = "Sprinting speed boost";
            boost.amount = 0.3f;
            boost.operation = 2;
            boost.operand = 2;
            boost.serializable = false;
            state.modifiers.push_back(boost);
        } else if (!sprinting) {
            std::erase_if(state.modifiers, IsSprintModifier);
        }
        state.value = physics::RecalculateAttribute(state.base, ModifierValues(state.modifiers), state.value,
                                                    state.limits);
        return withFreeze(state.value);
    }

    std::vector<GameSession::EffectState> GameSession::GetEffects() const {
        std::lock_guard lock(statusMutex);
        std::vector<EffectState> out;
        const uint64_t now = motionState.LastAuthTick();
        for (const ActiveEffect& e : playerState.activeEffects) {
            EffectState s;
            s.id = e.id;
            s.amplifier = e.amplifier;
            s.ambient = e.ambient;
            s.particles = e.particles;
            s.ticks = physics::bds::StatusEffectTicksAt(e.duration, e.appliedTick, now);
            if (s.ticks == 0)
                continue;
            out.push_back(s);
        }
        return out;
    }

    void GameSession::ClearDeath() {
        std::lock_guard<std::mutex> lk(playerState.deathMutex);
        playerState.deathPending = false;
    }

    bool GameSession::TakeChargedItemUseReset() {
        return playerState.chargedItemUseReset.exchange(false);
    }

    bool GameSession::TakeServerStoppedUsingItem() {
        return playerState.serverStoppedUsingItem.exchange(false);
    }

    void GameSession::ApplyGameTypeAbilities(int worldGameType) {
        const int mode = playerState.gameType.load();
        const int type = mode == 5 ? worldGameType : mode;
        if (type == 1) {
            playerState.mayFly = true;
            playerState.instabuild = true;
            playerState.noClip = false;
        } else if (type == 0 || type == 2) {
            playerState.mayFly = false;
            playerState.instabuild = false;
            playerState.isFlying = false;
            playerState.noClip = false;
        }
    }

    int GameSession::GameType() const {
        const int mode = playerState.gameType.load();
        if (mode != 5)
            return mode;
        std::lock_guard<std::mutex> lk(worldState.settingsMutex);
        return worldState.settings.worldGameMode == 5 ? 0 : worldState.settings.worldGameMode;
    }

    bool GameSession::Spectator() const {
        const int mode = GameType();
        return mode == 6 || mode == 3 || mode == 4 || playerState.noClip;
    }

    bool GameSession::NoClip() const {
        return playerState.noClip || GameType() == 6;
    }

    bool GameSession::IsMovementAttribute(std::string_view name) {
        return name == "minecraft:movement" || name == "minecraft:underwater_movement" ||
               name == "minecraft:lava_movement" || name == "minecraft:air_drag_modifier";
    }

    std::vector<GameSession::AttributeUpdate> GameSession::TakeAttributeUpdates() {
        std::lock_guard lock(playerState.attrMutex);
        std::vector<AttributeUpdate> updates;
        updates.swap(playerState.pendingAttributeUpdates);
        return updates;
    }

    std::vector<GameSession::FreezeUpdate> GameSession::TakeFreezeUpdates() {
        std::lock_guard lock(playerState.attrMutex);
        std::vector<FreezeUpdate> updates;
        updates.swap(playerState.freezeUpdates);
        return updates;
    }

    std::vector<GameSession::GlideUpdate> GameSession::TakeGlideUpdates() {
        std::lock_guard lock(playerState.attrMutex);
        std::vector<GlideUpdate> updates;
        updates.swap(playerState.glideUpdates);
        return updates;
    }

    void GameSession::ResetLocalPlayer() {
        playerState.ResetAbilities();
        {
            std::lock_guard lock(playerState.attrMutex);
            playerState.ResetAttributesLocked();
            motionState.ownSeatOffset.reset();
            motionState.ownRiderRotation = {};
        }
        playerState.chargedItemUseReset = false;
        playerState.serverUsingItem = false;
        playerState.serverStoppedUsingItem = false;
    }

    void GameSession::ResetActiveEffectsLocked() {
        playerState.activeEffects.clear();
        playerState.pendingMovementEffects.clear();
        playerState.pendingEffectUpdates.clear();
        motionState.serverMotions.clear();
    }
}
