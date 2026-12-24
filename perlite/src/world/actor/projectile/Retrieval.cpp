#include "world/actor/projectile/Retrieval.hpp"

#include "network/session/Session.hpp"
#include "world/actor/access/Level.hpp"
#include "world/actor/access/Outbox.hpp"
#include "world/actor/component/Components.hpp"
#include "world/actor/spawn/Spawner.hpp"
#include "world/inventory/Inventory.hpp"

namespace perlin::server::actor {
    bool Retrieval::collect(entt::entity projectile, Session& player) const {
        const ItemStack stack = world->get<Recoverable>(projectile).stack;
        if (stack.Empty() || world->ctx().get<Level>().server.events.ItemPickup(player, stack) ||
            player.Inventory().Give(stack) != 0) {
            return false;
        }
        player.SendInventory();
        world->ctx().get<Outbox>().taken.push_back({world->get<ActorId>(projectile).value, player.Id()});
        Spawner(*world).remove(projectile);
        return true;
    }

    void Retrieval::expire(entt::entity projectile) const {
        if (const auto* kept = world->try_get<Recoverable>(projectile);
            kept && world->all_of<Trident>(projectile)) {
            const auto& at = world->get<Position>(projectile);
            world->ctx().get<Level>().dropItem(kept->stack, at.x, at.y, at.z, 0, 0.1, 0);
        }
        Spawner(*world).remove(projectile);
    }
}
