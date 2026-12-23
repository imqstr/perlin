#pragma once

#include "client/systems/model/EntityTracker.hpp"
#include <entt/entity/registry.hpp>

namespace perlin::entity {
    struct EntityTracker::ActorRegistry {
        // The network index and the snapshot cache borrow stable component addresses.
        struct Actor final : Entity {
            static constexpr bool in_place_delete = true;
            static constexpr std::size_t page_size = 32;
            entt::entity handle = entt::null;
        };

        struct Pickup {
            uint64_t collector;
            double startMs;
            glm::dvec3 from;
        };

        struct Death {
            double startMs;
        };

        struct Retained {};
        struct Boss {};

        entt::registry world;
        std::unordered_map<uint64_t, Actor&> byRuntime;

        std::vector<const Entity*> bossOrder;

        void assignType(Actor& actor, const std::string& type) {
            actor.type = type;
            const bool boss = actor.type == "minecraft:wither" || actor.type == "minecraft:ender_dragon";
            if (boss == world.all_of<Boss>(actor.handle)) {
                return;
            }
            if (boss) {
                world.emplace<Boss>(actor.handle);
            } else {
                world.remove<Boss>(actor.handle);
            }
            bossOrder.clear();
        }

        template <class Visit> void visitBosses(Visit&& visit) {
            const auto bosses = world.view<Boss>();
            if (bosses.empty()) {
                return;
            }
            if (bosses.size() == 1) {
                visit(world.get<Actor>(bosses.front()));
                return;
            }
            // Legacy HUD ties use the original runtime map order, including after a rehash.
            if (bossOrder.empty()) {
                bossOrder.reserve(bosses.size());
                for (const auto& [id, actor] : byRuntime) {
                    if (bosses.contains(actor.handle)) {
                        bossOrder.push_back(&actor);
                    }
                }
            }
            for (const auto* actor : bossOrder) {
                visit(*actor);
            }
        }

        Actor& create(uint64_t id) {
            const auto handle = world.create();
            auto& actor = world.emplace<Actor>(handle);
            actor.handle = handle;
            actor.runtimeId = id;
            const auto buckets = byRuntime.bucket_count();
            byRuntime.emplace(id, actor);
            if (buckets != byRuntime.bucket_count()) {
                bossOrder.clear();
            }
            return actor;
        }

        void destroy(Actor& actor) {
            if (world.all_of<Boss>(actor.handle)) {
                bossOrder.clear();
            }
            byRuntime.erase(actor.runtimeId);
            world.destroy(actor.handle);
        }

        void clear() {
            bossOrder.clear();
            byRuntime.clear();
            world.clear();
            world.storage<Actor>().shrink_to_fit();
            world.storage<Pickup>().shrink_to_fit();
        }
    };
}
