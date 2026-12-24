#pragma once
#include "client/systems/actor/EntityTracker.hpp"
#include "client/systems/actor/component/shared/Death.hpp"
#include "client/systems/actor/component/shared/OnGround.hpp"
#include "client/systems/actor/component/shared/Self.hpp"
#include "client/systems/actor/component/shared/Ticked.hpp"
#include "client/systems/actor/component/shared/WorldClock.hpp"

#include <entt/entity/registry.hpp>
#include <tuple>

namespace perlin::entity {
    template <class Core, class Extras> class ActorReader;

    // The group keeps the core components of an actor at the same index, so one lookup finds all of them.
    template <class... Core, class... Extra> class ActorReader<ActorView<Core...>, ActorView<Extra...>> {
    public:
        explicit ActorReader(entt::registry& world)
            : columns(world.storage<Core>()..., world.storage<Extra>()..., world.storage<OnGround>(),
                      world.storage<Ticked>(), world.storage<Self>(), world.storage<Death>()),
              clock(world.ctx().emplace<WorldClock>()) {
            static_cast<void>(world.group<Core...>());
        }

        void read(entt::entity actor, Entity& out) const {
            const auto index = column<Transform>().index(actor);
            ((static_cast<Core&>(out) = at<Core>(index)), ...);
            ((static_cast<Extra&>(out) = findOr<Extra>(actor, absent)), ...);
            out.onGround = column<OnGround>().contains(actor);
            out.ticked = column<Ticked>().contains(actor);
            out.isSelf = column<Self>().contains(actor);
            out.dying = column<Death>().contains(actor);
            out.boxSent = column<CollisionBox>().contains(actor);
            out.javaEdition = column<JavaMotion>().contains(actor);
            out.ridden = out.riddenByPlayer = false;
            out.tick = clock.ticks;
            out.hasMobMotion = column<MobMotion>().contains(actor);
            out.localOnly = column<LocalOnly>().contains(actor);
        }

    private:
        template <class Component> using Column = const entt::storage_for_t<Component>&;

        template <class Component> Column<Component> column() const {
            return std::get<Column<Component>>(columns);
        }

        template <class Component> const Component& at(std::size_t index) const {
            constexpr auto page = entt::component_traits<Component>::page_size;
            return column<Component>().raw()[index / page][index % page];
        }

        template <class Component>
        const Component& findOr(entt::entity actor, const Component& fallback) const {
            return column<Component>().contains(actor) ? column<Component>().get(actor) : fallback;
        }

        static inline const ActorView<Extra...> absent{};
        std::tuple<Column<Core>..., Column<Extra>..., Column<OnGround>, Column<Ticked>, Column<Self>,
                   Column<Death>>
            columns;
        const WorldClock& clock;
    };
}
