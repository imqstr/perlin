#include "client/systems/player/system/bedrock/travel/AirDragSystem.hpp"

#include "client/systems/player/system/bedrock/travel/Hover.hpp"
#include "world/movement/VerticalMotion.hpp"

#include <optional>

namespace perlin::movement {
    namespace bds = physics::bds;

    namespace {
        template <class Actors> std::optional<float> hoverDrag(const Actors& actors, entt::entity actor) {
            const auto* move = actors.template find<physics::MoveVector>(actor);
            if (!move || !actors.template has<Flying>(actor) || !hovers(*move)) {
                return std::nullopt;
            }
            return actors.template has<Creative>(actor) ? 0.375f : 0.75f;
        }

        void slowHorizontally(physics::State& state, float retention) {
            state.vx = bds::DampComponent(static_cast<float>(state.vx), retention);
            state.vz = bds::DampComponent(static_cast<float>(state.vz), retention);
        }
    }

    void dragInAir(Query<ReadWrite<physics::State>, Read<physics::Attributes>, Read<Footing>, Has<WalkTravel>,
                         Maybe<ClimbsWall, Creative, Flying, Weightless, physics::MoveVector>>
                       actors) {
        for (const auto [actor, state, attributes, footing] : actors.each()) {
            if (!actors.has<ClimbsWall>(actor)) {
                state.vy = bds::GroundVerticalDrag(static_cast<float>(state.vy),
                                                   !actors.has<Weightless>(actor), attributes.airDrag);
            }
            const auto hover = hoverDrag(actors, actor);
            slowHorizontally(
                state, hover ? bds::FlyingHorizontalRetention(footing.friction, hover, attributes.airDrag)
                             : 0.91f * footing.friction);
        }
    }

    void dragFlight(Query<ReadWrite<physics::State>, Read<physics::Attributes>, Read<Footing>,
                          Has<FlightTravel>, Maybe<Creative, Flying, NoClip, physics::MoveVector>>
                        flyers) {
        for (const auto [actor, state, attributes, footing] : flyers.each()) {
            const float friction = flyers.has<NoClip>(actor) ? 1.0f : footing.friction;
            slowHorizontally(state, bds::FlyingHorizontalRetention(friction, hoverDrag(flyers, actor),
                                                                   attributes.airDrag));
            state.vy =
                bds::FlyingVerticalDrag(static_cast<float>(state.vy), state.fallDistance, attributes.airDrag);
        }
    }
}
