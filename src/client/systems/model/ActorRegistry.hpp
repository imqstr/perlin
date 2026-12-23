#pragma once

#include "client/systems/model/component/Actor.hpp"
#include "client/systems/model/component/BlockCollision.hpp"
#include "client/systems/model/component/Boss.hpp"
#include "client/systems/model/component/Collected.hpp"
#include "client/systems/model/component/Falling.hpp"
#include "client/systems/model/component/Interpolation.hpp"
#include "client/systems/model/component/ServerPose.hpp"
#include "client/systems/model/component/Squish.hpp"
#include "client/systems/model/system/ActorTick.hpp"
#include "client/systems/model/system/FallingMotion.hpp"

#include <entt/entity/registry.hpp>

namespace perlin::entity {
    struct EntityTracker::ActorRegistry {
        entt::registry world;
        std::span<const ecs::System> systems = bedrockActorSystems();
        std::unordered_map<uint64_t, Actor&> byRuntime;

        std::vector<const Entity*> bossOrder;

        ActorRegistry() {
            world.ctx().emplace<BlockCollision>();
        }

        void assignType(Actor& actor, const std::string& type) {
            actor.type = type;
            if (type == "minecraft:slime" || type == "minecraft:magma_cube") {
                world.emplace_or_replace<Squish>(actor.handle);
            } else {
                world.remove<Squish>(actor.handle);
            }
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

        template <class Change> void eachPose(const Actor& actor, Change&& change) {
            if (auto* server = world.try_get<ServerPose>(actor.handle)) {
                change(*server);
            }
            if (auto* motion = world.try_get<Interpolation>(actor.handle)) {
                change(motion->target);
                if (motion->queued) {
                    change(*motion->queued);
                }
            }
        }

        void turnHead(Actor& actor, float yaw) {
            actor.headYaw = yaw;
            eachPose(actor, [yaw](Pose& pose) {
                pose.headYaw = yaw;
            });
        }

        void settleTnt(Actor& actor) {
            if (auto* falling = world.try_get<Falling>(actor.handle)) {
                liftOutOfBlocks(actor, *falling, world.ctx().get<BlockCollision>());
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
            world.storage<Collected>().shrink_to_fit();
        }
    };
}
