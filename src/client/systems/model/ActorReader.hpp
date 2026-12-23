#pragma once
#include "client/systems/model/EntityTracker.hpp"

#include <entt/entity/registry.hpp>
#include <tuple>

namespace perlin::entity {
    template <class Core, class Extras> class ActorReader;

    // The group keeps the core components of an actor at the same index, so one lookup finds all of them.
    template <class... Core, class... Extra> class ActorReader<ActorView<Core...>, ActorView<Extra...>> {
    public:
        explicit ActorReader(entt::registry& world)
            : core(world.storage<Core>()...), extras(world.storage<Extra>()...) {
            static_cast<void>(world.group<Core...>());
        }

        void read(entt::entity actor, Entity& out) const {
            const auto index = std::get<0>(core).index(actor);
            ((static_cast<Core&>(out) = at<Core>(index)), ...);
            ((static_cast<Extra&>(out) = findOr<Extra>(actor, absent)), ...);
        }

    private:
        template <class Component> using Column = const entt::storage_for_t<Component>&;

        template <class Component> const Component& at(std::size_t index) const {
            constexpr auto page = entt::component_traits<Component>::page_size;
            return std::get<Column<Component>>(core).raw()[index / page][index % page];
        }

        template <class Component>
        const Component& findOr(entt::entity actor, const Component& fallback) const {
            const auto& column = std::get<Column<Component>>(extras);
            return column.contains(actor) ? column.get(actor) : fallback;
        }

        static inline const ActorView<Extra...> absent{};
        std::tuple<Column<Core>...> core;
        std::tuple<Column<Extra>...> extras;
    };
}
