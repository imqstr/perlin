#pragma once
#include "network/session/Session.hpp"

#include <cstdint>
#include <entt/entity/registry.hpp>

namespace perlin::server::actor {
    // A blow comes from a point; what it hits is pushed away from there.
    struct Blow {
        float damage = 0;
        double fromX = 0, fromZ = 0;
        Session* by = nullptr;
        float knockback = 0.4f;
    };

    class Combat {
    public:
        explicit Combat(entt::registry& world) : world(&world) {}

        // Whether the blow did anything.
        bool hurt(entt::entity actor, const Blow& blow) const;
        bool hurt(entt::entity actor, float damage) const;
        void die(entt::entity actor, Session* killer) const;
        // Kills the mobs of a type, or of every type. Returns how many.
        int killAll(const std::string& type) const;
        // Blows the crystal up, as every hit does.
        void destroyCrystal(entt::entity crystal, Session* by) const;
        // Takes the actor off the players' screens; it is over in a moment.
        void vanish(entt::entity actor) const;
        void ignite(entt::entity mob, int ticks) const;
        // A player strikes the actor with this id. False when there is nothing to strike within reach.
        bool attack(Session& by, uint64_t id, float damage, float knockback) const;

    private:
        // The part of a blow that gets past the moment after the last one.
        float dealt(entt::entity actor, float damage) const;
        void hurtDragon(entt::entity dragon, const Blow& blow) const;
        void split(entt::entity slime) const;

        entt::registry* world;
    };
}
