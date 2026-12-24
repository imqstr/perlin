#include "client/systems/multiplayer/session/MovementAttribute.hpp"
#include "world/movement/PlayerPhysics.hpp"
#include "world/movement/StatusEffect.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <string_view>
#include <utility>

namespace perlin::session {
    namespace {
        std::vector<physics::AttributeModifierValue>
        ModifierValues(const std::vector<proto::PlayerAttributesEntryModifiersEntry>& modifiers) {
            std::vector<physics::AttributeModifierValue> values;
            values.reserve(modifiers.size());
            for (const auto& m : modifiers)
                values.push_back({m.amount, m.operation, m.operand});
            return values;
        }

        bool IsSprintModifier(const proto::PlayerAttributesEntryModifiersEntry& m) {
            static constexpr std::string_view kSprintUuid = "d208fc00-42aa-4aad-9276-d5446530de43";
            if (m.id.size() != kSprintUuid.size() || m.name != "Sprinting speed boost" || m.operation != 2 ||
                m.operand != 2)
                return false;
            for (size_t i = 0; i < kSprintUuid.size(); ++i)
                if (std::tolower(static_cast<unsigned char>(m.id[i])) != kSprintUuid[i])
                    return false;
            return true;
        }

        int SpeedEffectLevel(std::span<const EffectState> effects,
                             const physics::bds::EffectSpeedModifier& modifier) {
            const auto effect = std::ranges::find(effects, modifier.effectId, &EffectState::id);
            return effect == effects.end() ? 0 : effect->amplifier + 1;
        }

        void MatchEffectsInMovementDefault(MovementAttributeState& state, float currentDefault,
                                           std::span<const EffectState> effects) {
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

    void MovementAttributeState::Apply(const proto::PlayerAttributesEntry& entry,
                                       std::span<const EffectState> activeEffects) {
        // An adjusted default and its effect can straddle a movement tick. Keep the
        // old base through the next prediction only. Repeated snapshots do not extend it.
        if (!known || !entry.modifiers.empty() || entry.current != entry.default_) {
            pendingDefaultFrames = 0;
        } else if (entry.default_ != base[2]) {
            previousDefault = base[2];
            pendingDefaultFrames = 2;
        }
        // The snapshot replaces every modifier. Sprint and the effects active when it arrived add
        // theirs back only when they next start.
        known = true;
        modifiers = entry.modifiers;
        for (size_t i = 0; i < speedEffects.size(); ++i)
            speedEffects[i] = {SpeedEffectLevel(activeEffects, physics::bds::kEffectSpeedModifiers[i]),
                               false};
        const float baseMin = std::fmin(entry.defaultMax, entry.defaultMin);
        base = {baseMin, entry.defaultMax,
                entry.defaultMax < entry.default_ ? entry.defaultMax : std::fmax(entry.default_, baseMin)};
        limits = {std::fmin(entry.max, entry.min), entry.max};
        value = physics::ClampAttribute(entry.current, limits[0], limits[1], ModifierValues(modifiers));
    }

    float MovementAttributeState::Predict(bool sprintingNow, std::optional<float> freezeStrength,
                                          std::span<const EffectState> effects) {
        const bool sprintChanged = std::exchange(sprinting, sprintingNow) != sprintingNow;
        std::optional<float> freeze;
        if (freezeStrength && std::fabs(*freezeStrength) > 0.00000011920929f)
            freeze = *freezeStrength * -0.05f;
        if (!known) {
            const float factor = 0.3f + 1.0f;
            float speed = freeze ? *freeze + 0.1f : 0.1f;
            for (const auto& modifier : physics::bds::kEffectSpeedModifiers)
                if (const int level = SpeedEffectLevel(effects, modifier))
                    speed *= modifier.amountPerLevel * static_cast<float>(level) + 1.0f;
            return sprinting ? factor * speed : speed;
        }

        const auto withFreeze = [&](float speed) {
            if (!freezeStrength)
                return speed;
            const auto isFreeze = [](const proto::PlayerAttributesEntryModifiersEntry& m) {
                return m.name == "Freeze effect";
            };
            std::optional<float> sent;
            for (const auto& m : modifiers)
                if (isFreeze(m))
                    sent = m.amount;
            if (sent == freeze)
                return speed;
            auto others = modifiers;
            std::erase_if(others, isFreeze);
            auto values = ModifierValues(others);
            if (freeze)
                values.push_back({*freeze, 0, 2});
            std::array<float, 2> bounds = limits;
            return physics::RecalculateAttribute(base, values, speed, bounds);
        };
        if (pendingDefaultFrames) {
            MatchEffectsInMovementDefault(*this, base[2], effects);
            if (pendingDefaultFrames)
                --pendingDefaultFrames;
        }
        bool effectsChanged = false;
        for (size_t i = 0; i < physics::bds::kEffectSpeedModifiers.size(); ++i) {
            const auto& modifier = physics::bds::kEffectSpeedModifiers[i];
            effectsChanged |= speedEffects[i].Sync(modifiers, modifier, SpeedEffectLevel(effects, modifier));
        }
        // The boost follows the start and the end of a sprint, not its state. A server snapshot that
        // arrives in the middle of a sprint keeps the value it sent.
        const bool present = std::ranges::any_of(modifiers, IsSprintModifier);
        const bool boostChanged = sprintChanged && sprinting != present;
        if (!boostChanged && !effectsChanged)
            return withFreeze(value);
        if (boostChanged && sprinting) {
            proto::PlayerAttributesEntryModifiersEntry boost;
            boost.id = "d208fc00-42aa-4aad-9276-d5446530de43";
            boost.name = "Sprinting speed boost";
            boost.amount = 0.3f;
            boost.operation = 2;
            boost.operand = 2;
            boost.serializable = false;
            modifiers.push_back(boost);
        } else if (boostChanged) {
            std::erase_if(modifiers, IsSprintModifier);
        }
        value = physics::RecalculateAttribute(base, ModifierValues(modifiers), value, limits);
        return withFreeze(value);
    }
}
