#include "server/level/DroppedItems.hpp"

#include "network/session/Session.hpp"
#include "plugin/PluginEvents.hpp"

#include <cmath>
#include <numbers>

namespace perlin::server {
    DroppedItems::DroppedItems(ActorWorlds& actors, PluginEvents& events) : actors(actors), events(events) {}

    void DroppedItems::Spawn(const ItemStack& stack, const Throw& from, int pickupDelay, bool fromFishing) {
        if (!stack.Empty())
            actors.In(from.dimension)
                .Spawn()
                .item(nextId++, stack, {from.x, from.y, from.z}, {from.vx, from.vy, from.vz}, pickupDelay,
                      fromFishing);
    }

    void DroppedItems::SpawnFrom(Session& by, ItemStack stack, bool askPlugins) {
        if (stack.Empty())
            return;
        if (askPlugins && events.ItemDrop(by, stack)) {
            const int remaining = by.Inventory().Give(stack);
            by.SendInventory();
            if (remaining == 0)
                return;
            // What does not fit back in still goes to the ground.
            stack.count = static_cast<uint16_t>(remaining);
        }
        std::uniform_real_distribution<double> unit(0.0, 1.0);
        const double yaw = by.Yaw() * std::numbers::pi / 180.0, pitch = by.Pitch() * std::numbers::pi / 180.0;
        const double spin = unit(rng) * 2.0 * std::numbers::pi, spread = 0.02 * unit(rng);
        const double lift = (unit(rng) - unit(rng)) * 0.1;
        Spawn(stack,
              {by.DimensionId(), by.X(), by.Y() - 0.3, by.Z(),
               -std::sin(yaw) * std::cos(pitch) * 0.3 + std::cos(spin) * spread,
               -std::sin(pitch) * 0.3 + 0.1 + lift,
               std::cos(yaw) * std::cos(pitch) * 0.3 + std::sin(spin) * spread},
              40);
    }

    const std::vector<entt::handle>* DroppedItems::Over(const BlockPos& block) {
        if (byBlock.empty())
            for (int d = 0; d < kDimensionCount; ++d)
                for (const entt::handle& item : actors.In(d).Items()) {
                    const auto& p = item.get<actor::Position>();
                    const BlockPos at = BlockPos::Containing(d, p.x, p.y, p.z);
                    byBlock[at].push_back(item);
                    byBlock[at.Down()].push_back(item);
                }
        const auto it = byBlock.find(block);
        return it == byBlock.end() ? nullptr : &it->second;
    }
}
