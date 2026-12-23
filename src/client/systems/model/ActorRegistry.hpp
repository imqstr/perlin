#pragma once

#include "client/systems/model/ActorReader.hpp"
#include "client/systems/model/component/BlockCollision.hpp"
#include "client/systems/model/component/Boss.hpp"
#include "client/systems/model/component/Collected.hpp"
#include "client/systems/model/component/Corpse.hpp"
#include "client/systems/model/component/Death.hpp"
#include "client/systems/model/component/Falling.hpp"
#include "client/systems/model/component/Interpolation.hpp"
#include "client/systems/model/component/OnGround.hpp"
#include "client/systems/model/component/ServerPose.hpp"
#include "client/systems/model/component/Squish.hpp"
#include "client/systems/model/component/Ticked.hpp"
#include "client/systems/model/system/ActorTick.hpp"
#include "client/systems/model/system/FallingMotion.hpp"

namespace perlin::entity {
    struct EntityTracker::ActorRegistry {
        entt::registry world;
        ActorReader<ActorCore, ActorExtras> reader{world};
        std::span<const ecs::System> systems = bedrockActorSystems();
        std::unordered_map<uint64_t, entt::entity> byRuntime;
        std::unordered_map<int64_t, uint64_t> byUnique;
        std::unordered_map<int64_t, int64_t> pendingRides;
        struct {
            uint64_t runtimeId = 0;
            glm::dvec3 feet{0.0};
        } viewer;

        ActorRegistry() {
            world.ctx().emplace<BlockCollision>();
        }

        entt::entity find(uint64_t runtimeId) const {
            const auto it = byRuntime.find(runtimeId);
            return it != byRuntime.end() ? it->second : entt::null;
        }

        entt::entity findUnique(int64_t uniqueId) const {
            const auto it = byUnique.find(uniqueId);
            return it != byUnique.end() ? find(it->second) : entt::null;
        }

        template <class Component> void set(entt::entity actor, bool on) {
            ecs::Change<Component>(world).set(actor, on);
        }

        // Every actor in the order of the runtime map.
        const std::vector<entt::entity>& ordered() {
            if (order.size() != byRuntime.size()) {
                order.clear();
                order.reserve(byRuntime.size());
                for (const auto& [id, actor] : byRuntime) {
                    order.push_back(actor);
                }
            }
            return order;
        }

        // A conservative subset for ordinary movement.
        const std::vector<entt::entity>& solid() {
            if (solidDirty) {
                solids.clear();
                for (const auto actor : ordered()) {
                    const auto& e = world.get<Actor>(actor);
                    if (e.Has(flag::Stackable) || e.type == "minecraft:falling_block" ||
                        e.type == "minecraft:cushion" || e.type == "minecraft:boat") {
                        solids.push_back(actor);
                    }
                }
                solidDirty = false;
            }
            return solids;
        }

        void solidChanged() {
            solidDirty = true;
        }

        void assignType(entt::entity actor, const std::string& type) {
            world.get<Actor>(actor).type = type;
            set<Squish>(actor, type == "minecraft:slime" || type == "minecraft:magma_cube");
            set<Boss>(actor, type == "minecraft:wither" || type == "minecraft:ender_dragon");
        }

        template <class Visit> void visitBosses(Visit&& visit) {
            const auto bosses = world.view<Boss>();
            if (bosses.size() == 1) {
                visit(bosses.front());
            } else if (!bosses.empty()) {
                // HUD ties use the runtime map order.
                for (const auto actor : ordered()) {
                    if (bosses.contains(actor)) {
                        visit(actor);
                    }
                }
            }
        }

        template <class Change> void eachPose(entt::entity actor, Change&& change) {
            if (auto* server = world.try_get<ServerPose>(actor)) {
                change(*server);
            }
            if (auto* motion = world.try_get<Interpolation>(actor)) {
                change(motion->target);
                if (motion->queued) {
                    change(*motion->queued);
                }
            }
        }

        void turnHead(entt::entity actor, float yaw) {
            world.get<Transform>(actor).headYaw = yaw;
            eachPose(actor, [yaw](ActorPose& pose) {
                pose.headYaw = yaw;
            });
        }

        void place(entt::entity actor, const ActorPose& pose) {
            world.get<Transform>(actor) = {pose};
            world.get<PreviousTransform>(actor).set(pose);
        }

        void settleTnt(entt::entity actor) {
            auto* falling = world.try_get<Falling>(actor);
            if (!falling || !falling->tnt) {
                return;
            }
            const auto& blocks = world.ctx().get<BlockCollision>();
            const auto* box = world.try_get<CollisionBox>(actor);
            auto& transform = world.get<Transform>(actor);
            if (blocks.terrain.Ready(transform.pos, transform.pos, fallingHalfWidth(box))) {
                liftOutOfBlocks(transform, world.get<PreviousTransform>(actor), world.get<Velocity>(actor),
                                box, *falling, blocks);
            }
        }

        // An existing actor keeps its place in the runtime map.
        entt::entity create(uint64_t runtimeId) {
            auto& actor = byRuntime.try_emplace(runtimeId, entt::null).first->second;
            if (actor != entt::null) {
                world.destroy(actor);
            }
            actor = world.create();
            world.emplace<Actor>(actor).runtimeId = runtimeId;
            world.emplace<Transform>(actor);
            world.emplace<PreviousTransform>(actor);
            world.emplace<Velocity>(actor);
            world.emplace<MoveSerial>(actor);
            world.emplace<OnGround>(actor);
            changed();
            return actor;
        }

        // A server spawn replaces the actor unless it describes the same one again.
        entt::entity spawn(uint64_t runtimeId, int64_t uniqueId, const std::string& type,
                           const std::string& uuid = {});

        void destroy(entt::entity actor) {
            const auto& e = world.get<Actor>(actor);
            if (const auto it = byUnique.find(e.uniqueId);
                it != byUnique.end() && it->second == e.runtimeId) {
                byUnique.erase(it);
            }
            byRuntime.erase(e.runtimeId);
            world.destroy(actor);
            changed();
        }

        void clear() {
            byRuntime.clear();
            byUnique.clear();
            pendingRides.clear();
            world.clear();
            world.storage<Actor>().shrink_to_fit();
            world.storage<Collected>().shrink_to_fit();
            changed();
            order.shrink_to_fit();
            solids.shrink_to_fit();
        }

        void read(entt::entity actor, Entity& out) const {
            reader.read(actor, out);
            out.onGround = world.all_of<OnGround>(actor);
            out.ticked = world.all_of<Ticked>(actor);
            out.boxSent = world.all_of<CollisionBox>(actor);
            out.javaEdition = world.all_of<JavaMotion>(actor);
        }

        void markDying(entt::entity actor, double now) {
            auto& e = world.get<Actor>(actor);
            // Bedrock cushions break in place even when the server sends a mob death event.
            if (e.dying || (e.type == "minecraft:cushion" && !world.all_of<JavaMotion>(actor))) {
                return;
            }
            world.emplace_or_replace<Death>(actor, now);
            e.dying = true;
        }

        void stepCorpses();
        void stepPickups();

        void revive(entt::entity actor) {
            world.get<Actor>(actor).dying = false;
            world.remove<Death, Corpse>(actor);
        }

    private:
        std::vector<entt::entity> order, solids;
        bool solidDirty = true;

        void changed() {
            order.clear();
            solids.clear();
            solidDirty = true;
        }
    };
}
