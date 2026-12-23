#pragma once
#include "client/systems/multiplayer/MovementSpeedEffect.hpp"
#include "client/systems/multiplayer/session/Views.hpp"

#include <array>
#include <optional>
#include <span>
#include <vector>

namespace perlin::session {
    // The walking speed as the player computes it between two updates of the server.
    struct MovementAttributeState {
        // The server's snapshot replaces the value and every modifier.
        void Apply(const proto::PlayerAttributesEntry& entry, std::span<const EffectState> activeEffects);
        // The speed of one tick, which counts the start and the end of sprints and effects.
        float Predict(bool sprintingNow, std::optional<float> freezeStrength = std::nullopt,
                      std::span<const EffectState> effects = {});

        bool known = false;
        std::vector<proto::PlayerAttributesEntryModifiersEntry> modifiers;
        std::array<MovementSpeedEffect, physics::bds::kEffectSpeedModifiers.size()> speedEffects{};
        bool sprinting = false;
        std::array<float, 3> base{};
        std::array<float, 2> limits{};
        float value = 0.1f;
        float previousDefault = 0.0f;
        int pendingDefaultFrames = 0;
    };
}
