#pragma once
#include "network/session/Session.hpp"
#include "world/actor/access/Level.hpp"
#include "world/actor/access/Random.hpp"
#include "world/actor/component/FishingHook.hpp"
#include "world/actor/component/Position.hpp"
#include "world/inventory/Inventory.hpp"

#include <entt/entity/registry.hpp>

namespace perlin::server::actor {
    namespace fishing {
        // The rod that the hook hangs on, or null when the player holds another item by now.
        const ItemStack* activeRod(Session& player, const FishingHook& hook);
        bool withinLine(const Position& hook, const Session& player);
        // Whether a place is loaded and between the top and the bottom of the world.
        bool reachesWorld(const Level& level, const Block& at);
        bool reachesWorld(const Level& level, const Position& at);
        bool water(const Level& level, const Block& at);
        // Starts to wait for the next fish.
        void wait(FishingHook& hook, const ItemStack& rod, Random& random);

        // Casts the rod in the player's hand, or pulls the hook back in. False when it is no rod.
        bool useRod(entt::registry& world, Session& player);
    }
}
