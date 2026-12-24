#pragma once
#include "client/systems/player/component/shared/Flying.hpp"
#include "client/systems/player/component/bedrock/ForcedSneak.hpp"
#include "client/systems/player/component/shared/Gliding.hpp"
#include "client/systems/player/component/shared/SneakInput.hpp"
#include "client/systems/player/component/shared/Swimming.hpp"
#include "world/movement/MovementEffects.hpp"

#include <entt/entity/entity.hpp>

namespace perlin::movement {
    template <class Actors> bool holdsSneak(const Actors& actors, entt::entity actor) {
        const auto* key = actors.template find<SneakInput>(actor);
        return key && key->held;
    }

    template <class Actors> bool sneaks(const Actors& actors, entt::entity actor) {
        return holdsSneak(actors, actor) && !actors.template has<Flying>(actor);
    }

    // The body is low because the player sneaks or because nothing else fits.
    template <class Actors> bool crouches(const Actors& actors, entt::entity actor) {
        return (holdsSneak(actors, actor) || actors.template has<ForcedSneak>(actor)) &&
               !actors.template has<Flying>(actor);
    }

    template <class Actors> bool swims(const Actors& actors, entt::entity actor) {
        return actors.template has<Swimming>(actor) && !actors.template has<Gliding>(actor);
    }

    // The grace of a dolphin makes swimming faster.
    template <class Actors> float swimBoost(const Actors& actors, entt::entity actor) {
        const auto* effects = actors.template find<physics::bds::MovementEffects>(actor);
        return effects ? physics::bds::SwimSpeedMultiplier(swims(actors, actor), *effects) : 1.0f;
    }
}
