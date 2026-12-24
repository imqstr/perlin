// Short ways for the tests to look at the server's actors and to change them.
#pragma once
#include "server/Server.hpp"
#include "world/actor/component/ActorId.hpp"
#include "world/actor/component/Definition.hpp"
#include "world/actor/component/DroppedItem.hpp"
#include "world/actor/component/Position.hpp"

#include <algorithm>
#include <string_view>
#include <vector>

namespace perlin::server::testactors {
    inline uint64_t idOf(const entt::handle& actor) {
        return actor.get<actor::ActorId>().value;
    }

    inline bool isType(const entt::handle& actor, std::string_view type) {
        return actor.get<actor::Definition>().def->id == type;
    }

    inline void place(const entt::handle& actor, double x, double y, double z) {
        actor.get<actor::Position>() = {x, y, z};
    }

    // The number of a component that is only there while it counts, 0 without it.
    template <class Component> int ticksOf(const entt::handle& actor) {
        const auto* component = actor.try_get<Component>();
        return component ? component->ticks : 0;
    }

    template <class... Components> bool anyActor(ActorManager& actors) {
        return std::ranges::any_of(actors.All(), [](const auto& actor) {
            return actor.template all_of<Components...>();
        });
    }

    inline std::vector<actor::DroppedItem> droppedItems(Server& server) {
        std::vector<actor::DroppedItem> out;
        for (int dimension = 0; dimension < kDimensionCount; ++dimension) {
            for (const auto& item : server.actors.In(dimension).Items()) {
                out.push_back(item.get<actor::DroppedItem>());
            }
        }
        return out;
    }
}
