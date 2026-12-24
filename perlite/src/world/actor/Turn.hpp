#pragma once
#include "util/Ecs.hpp"

#include <functional>
#include <tuple>

namespace perlin::server::actor {
    using namespace ecs;

    // Actors act one after the other: each sees what the ones before it did in the same tick, and all
    // draw from one random sequence. A system of the turn names the actor that acts with Self, which
    // takes the terms of a Query.
    template <class... Terms> class Self {
        using Get = typename ecs::detail::Join<typename ecs::detail::Split<Terms>::Get...>::type;
        using Exclude = typename ecs::detail::Join<typename ecs::detail::Split<Terms>::Exclude...>::type;
        using Ask = typename ecs::detail::Join<typename ecs::detail::Split<Terms>::Ask...>::type;

    public:
        explicit Self(entt::registry& world)
            : world(&world), matching(ecs::detail::view(world, Get{}, Exclude{})) {}

        bool take(entt::entity next) {
            actor = next;
            return matching.contains(next);
        }
        operator entt::entity() const {
            return actor;
        }
        auto operator*() const {
            return matching.get(actor);
        }
        template <class T> const T* find() const {
            return find<T>(actor);
        }
        template <class T> const T* find(entt::entity other) const {
            static_assert(ecs::detail::contains<T>(Ask{}), "declare the component with Maybe");
            return world->template try_get<T>(other);
        }
        template <class... T> bool has() const {
            return has<T...>(actor);
        }
        template <class... T> bool has(entt::entity other) const {
            static_assert((ecs::detail::contains<T>(Ask{}) && ...), "declare the component with Maybe");
            return world->template all_of<T...>(other);
        }

    private:
        const entt::registry* world;
        decltype(ecs::detail::view(std::declval<entt::registry&>(), Get{}, Exclude{})) matching;
        entt::entity actor = entt::null;
    };

    // Write access to components that any actor may have.
    template <class... T> class Reach {
    public:
        explicit Reach(entt::registry& world) : world(&world) {}

        template <class C> C* find(entt::entity actor) const {
            static_assert((std::same_as<C, T> || ...), "declare the component with Reach");
            return world->template try_get<C>(actor);
        }

    private:
        entt::registry* world;
    };

    // Shared data that the system may change.
    template <class T> class SharedWrite {
    public:
        explicit SharedWrite(entt::registry& world) : value(&world.ctx().get<T>()) {}

        T& operator*() const {
            return *value;
        }
        T* operator->() const {
            return value;
        }

    private:
        T* value;
    };

    struct TurnState {
        bool over = false;
    };

    // Nothing after this system happens to the actor in this tick.
    class EndTurn {
    public:
        explicit EndTurn(entt::registry& world) : state(&world.ctx().get<TurnState>()) {}

        void operator()() const {
            state->over = true;
        }

    private:
        TurnState* state;
    };

    using Act = std::function<void(entt::entity)>;
    using TurnSystem = Act (*)(entt::registry&);

    namespace detail {
        template <class... Terms, class... Access>
        Act bind(void (*system)(Self<Terms...>, Access...), entt::registry& world) {
            return [system, self = Self<Terms...>(world),
                    access = std::tuple<Access...>(Access(world)...)](entt::entity actor) mutable {
                if (self.take(actor)) {
                    std::apply(
                        [&](auto&... shared) {
                            system(self, shared...);
                        },
                        access);
                }
            };
        }
    }

    template <auto Function>
    constexpr TurnSystem turn = [](entt::registry& world) {
        return detail::bind(Function, world);
    };
}
