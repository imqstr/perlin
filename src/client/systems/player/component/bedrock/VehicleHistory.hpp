#pragma once
#include "client/systems/player/component/bedrock/RiderInput.hpp"
#include "client/systems/player/component/shared/TickHistory.hpp"
#include "client/systems/player/component/bedrock/AngularVelocity.hpp"
#include "client/systems/player/component/bedrock/BoatPaddles.hpp"
#include "client/systems/player/component/bedrock/HorseTraits.hpp"
#include "client/systems/player/component/bedrock/JumpCharge.hpp"
#include "client/systems/player/component/bedrock/Leashed.hpp"
#include "client/systems/player/component/bedrock/OnGround.hpp"
#include "client/systems/player/component/bedrock/PendingJump.hpp"
#include "client/systems/player/component/bedrock/Position.hpp"
#include "client/systems/player/component/bedrock/Rotation.hpp"
#include "client/systems/player/component/bedrock/Submersion.hpp"
#include "client/systems/player/component/bedrock/Velocity.hpp"
#include "client/systems/player/component/bedrock/WaveClock.hpp"
#include "world/movement/PlayerPhysics.hpp"

#include <entt/entity/registry.hpp>
#include <optional>
#include <tuple>
#include <type_traits>

namespace perlin::movement::vehicle {
    // A copy of some components of an actor, also of their absence.
    template <class... Component> class Snapshot {
    public:
        Snapshot(const entt::registry& actors, entt::entity actor)
            : saved(save<Component>(actors, actor)...) {}

        void restore(entt::registry& actors, entt::entity actor) const {
            (load(actors, actor, std::get<std::optional<Component>>(saved)), ...);
        }

    private:
        template <class T> static std::optional<T> save(const entt::registry& actors, entt::entity actor) {
            if (!actors.all_of<T>(actor)) {
                return std::nullopt;
            }
            if constexpr (std::is_empty_v<T>) {
                return T{};
            } else {
                return actors.get<T>(actor);
            }
        }
        template <class T>
        static void load(entt::registry& actors, entt::entity actor, const std::optional<T>& value) {
            if (value) {
                actors.emplace_or_replace<T>(actor, *value);
            } else {
                actors.remove<T>(actor);
            }
        }

        std::tuple<std::optional<Component>...> saved;
    };

    // What a tick was given and what it left behind.
    template <class Given, class State> struct DrivenTick {
        uint64_t tick = 0;
        Given given;
        State after;
    };

    using BoatTick = DrivenTick<Snapshot<RiderInput, Leashed>,
                                Snapshot<Position, Velocity, Rotation, AngularVelocity, OnGround, BoatPaddles,
                                         Submersion, WaveClock, physics::bds::RecoveryState>>;
    using HorseTick = DrivenTick<Snapshot<RiderInput, HorseTraits>,
                                 Snapshot<physics::State, Rotation, JumpCharge, PendingJump, WaveClock>>;
}
