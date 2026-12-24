#pragma once
#include <concepts>
#include <entt/entity/registry.hpp>
#include <span>
#include <type_traits>
#include <utility>

// A system is a function whose parameters say everything it may touch:
//     void steer(Query<ReadWrite<Gliding>, Read<JumpInput>, Maybe<Instabuild>> gliders);
namespace perlin::ecs {
    template <class T> struct Read {};
    template <class T> struct ReadWrite {};
    template <class... T> struct Has {};
    template <class... T> struct Without {};
    template <class... T> struct Maybe {};

    namespace detail {
        template <class... T> struct List {};

        template <class... Lists> struct Join {
            using type = List<>;
        };
        template <class... A, class... Rest> struct Join<List<A...>, Rest...> {
            template <class... B> static List<A..., B...> with(List<B...>);
            using type = decltype(with(typename Join<Rest...>::type{}));
        };

        template <class Term> struct Split;
        template <class T> struct Split<Read<T>> {
            using Get = List<const T>;
            using Exclude = List<>;
            using Ask = List<>;
        };
        template <class T> struct Split<ReadWrite<T>> {
            using Get = List<T>;
            using Exclude = List<>;
            using Ask = List<>;
        };
        template <class... T> struct Split<Has<T...>> {
            static_assert((std::is_empty_v<T> && ...), "a component with data needs Read or ReadWrite");
            using Get = List<const T...>;
            using Exclude = List<>;
            using Ask = List<>;
        };
        template <class... T> struct Split<Without<T...>> {
            using Get = List<>;
            using Exclude = List<const T...>;
            using Ask = List<>;
        };
        template <class... T> struct Split<Maybe<T...>> {
            using Get = List<>;
            using Exclude = List<>;
            using Ask = List<T...>;
        };

        template <class... Get, class... Exclude>
        auto view(entt::registry& world, List<Get...>, List<Exclude...>) {
            return world.view<Get...>(entt::exclude<Exclude...>);
        }

        template <class T, class... Asked> constexpr bool contains(List<Asked...>) {
            return (std::same_as<T, Asked> || ...);
        }
    }

    template <class... Terms> class Query {
        using Get = typename detail::Join<typename detail::Split<Terms>::Get...>::type;
        using Exclude = typename detail::Join<typename detail::Split<Terms>::Exclude...>::type;
        using Ask = typename detail::Join<typename detail::Split<Terms>::Ask...>::type;

    public:
        explicit Query(entt::registry& world) : world(world), actors(detail::view(world, Get{}, Exclude{})) {}

        auto each() const {
            return actors.each();
        }
        template <class T> const T* find(entt::entity actor) const {
            static_assert(detail::contains<T>(Ask{}), "declare the component with Maybe");
            return world.try_get<T>(actor);
        }
        template <class... T> bool has(entt::entity actor) const {
            static_assert((detail::contains<T>(Ask{}) && ...), "declare the component with Maybe");
            return world.all_of<T...>(actor);
        }
        template <class... T> bool hasAny(entt::entity actor) const {
            static_assert((detail::contains<T>(Ask{}) && ...), "declare the component with Maybe");
            return world.any_of<T...>(actor);
        }

    private:
        const entt::registry& world;
        decltype(detail::view(std::declval<entt::registry&>(), Get{}, Exclude{})) actors;
    };

    template <class T> class Change {
    public:
        explicit Change(entt::registry& world) : world(world) {}

        void put(entt::entity actor, T value = {}) {
            world.emplace_or_replace<T>(actor, std::move(value));
        }
        void remove(entt::entity actor) {
            world.remove<T>(actor);
        }
        void set(entt::entity actor, bool on) {
            if (!on) {
                remove(actor);
            } else if (!world.all_of<T>(actor)) {
                put(actor);
            }
        }
        void clear() {
            world.clear<T>();
        }

    private:
        entt::registry& world;
    };

    template <class T> class Shared {
    public:
        explicit Shared(entt::registry& world) : value(world.ctx().get<T>()) {}

        const T& operator*() const {
            return value;
        }
        const T* operator->() const {
            return &value;
        }

    private:
        const T& value;
    };

    using System = void (*)(entt::registry&);

    namespace detail {
        template <class... Access> void call(void (*system)(Access...), entt::registry& world) {
            system(Access(world)...);
        }
    }

    inline void run(std::span<const System> systems, entt::registry& world) {
        for (const System system : systems) {
            system(world);
        }
    }

    template <auto Function>
    constexpr System system = [](entt::registry& world) {
        detail::call(Function, world);
    };
}
