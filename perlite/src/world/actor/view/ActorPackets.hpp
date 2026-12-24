#pragma once
#include "network/session/Session.hpp"
#include "world/actor/component/Shown.hpp"
#include "world/actor/view/ActorLook.hpp"

#include <cstdint>
#include <entt/entity/registry.hpp>
#include <span>

namespace perlin::server::actor {
    // The packets that show an actor to players, built from its components.
    class ActorPackets {
    public:
        explicit ActorPackets(entt::registry& world) : world(&world) {}

        bool visible(entt::entity actor) const;
        // Makes the actor appear for these players.
        void show(std::span<Session* const> players, entt::entity actor) const;
        Shown shownNow(entt::entity actor) const;

        bool moved(entt::entity actor, const Shown& shown) const;
        void notePose(entt::entity actor, Shown& shown) const;
        ActorLook look(entt::entity actor) const;
        int16_t held(entt::entity actor) const;

        Session::Encoded move(entt::entity actor) const;
        Session::Encoded motion(entt::entity actor) const;
        Session::Encoded data(entt::entity actor, const ActorLook& look) const;
        Session::Encoded health(entt::entity actor) const;
        Session::Encoded equipment(entt::entity actor) const;

    private:
        uint64_t flags(entt::entity actor) const;
        Session::Encoded item(entt::entity actor) const;
        Session::Encoded spawn(entt::entity actor) const;

        const entt::registry* world;
    };
}
