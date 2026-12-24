#pragma once
#include <entt/entity/registry.hpp>
#include <optional>
#include <tuple>
#include <type_traits>

namespace perlin::movement {
    // Some components of one actor, kept outside the registry. A component may be absent.
    template <class... Component> class Snapshot {
    public:
        Snapshot() = default;
        Snapshot(const entt::registry& actors, entt::entity actor) {
            (read<Component>(actors, actor), ...);
        }
        void restore(entt::registry& actors, entt::entity actor) const {
            (write<Component>(actors, actor), ...);
        }

        template <class T> bool has() const {
            return slot<T>().has_value();
        }
        template <class T> const T& get() const {
            return *slot<T>();
        }
        // Adds the component if it is absent.
        template <class T> T& edit() {
            auto& value = slot<T>();
            return value ? *value : value.emplace();
        }
        template <class T> void set(bool on) {
            if (!on) {
                slot<T>().reset();
            } else {
                edit<T>();
            }
        }

    private:
        template <class T> std::optional<T>& slot() {
            return std::get<std::optional<T>>(values);
        }
        template <class T> const std::optional<T>& slot() const {
            return std::get<std::optional<T>>(values);
        }
        template <class T> void read(const entt::registry& actors, entt::entity actor) {
            if constexpr (std::is_empty_v<T>) {
                set<T>(actors.all_of<T>(actor));
            } else if (const T* component = actors.try_get<T>(actor)) {
                slot<T>() = *component;
            }
        }
        template <class T> void write(entt::registry& actors, entt::entity actor) const {
            if (const auto& value = slot<T>()) {
                actors.emplace_or_replace<T>(actor, *value);
            } else {
                actors.remove<T>(actor);
            }
        }

        std::tuple<std::optional<Component>...> values;
    };
}
