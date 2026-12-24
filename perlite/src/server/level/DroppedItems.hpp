#pragma once
#include "server/level/ActorWorlds.hpp"
#include "world/actor/component/DroppedItem.hpp"
#include "world/actor/component/Position.hpp"
#include "world/actor/component/StackChanged.hpp"
#include "world/level/BlockPos.hpp"

#include <random>
#include <unordered_map>
#include <vector>

namespace perlin::server {
    class PluginEvents;
    class Session;

    // Drops items into the world, and lets hoppers collect them.
    class DroppedItems {
    public:
        struct Throw {
            int dimension = 0;
            double x = 0, y = 0, z = 0;
            double vx = 0, vy = 0, vz = 0;
        };

        DroppedItems(ActorWorlds& actors, PluginEvents& events);

        void Spawn(const ItemStack& stack, const Throw& from, int pickupDelay = 10, bool fromFishing = false);
        // The player drops the stack the way they look. A plugin can give it back to them.
        void SpawnFrom(Session& by, ItemStack stack, bool askPlugins = true);

        // Takes up to `count` of an item that lies over the block, for a hopper that offers `take`
        // the stack and gets back how many went in.
        template <class Take> bool CollectOver(const BlockPos& hopper, Take&& take);
        // Ends a round of CollectOver.
        void EndCollecting() {
            byBlock.clear();
        }

    private:
        const std::vector<entt::handle>* Over(const BlockPos& block);

        ActorWorlds& actors;
        PluginEvents& events;
        std::mt19937 rng{std::random_device{}()};
        std::unordered_map<BlockPos, std::vector<entt::handle>, BlockPosHash> byBlock;
        uint64_t nextId = 1'000'000;
    };

    template <class Take> bool DroppedItems::CollectOver(const BlockPos& hopper, Take&& take) {
        const auto* over = Over(hopper);
        if (!over)
            return false;
        for (const entt::handle& item : *over) {
            if (!item)
                continue;
            const double y = item.get<actor::Position>().y;
            auto& stack = item.get<actor::DroppedItem>().stack;
            const int taken = y < hopper.y + 0.50 || y > hopper.y + 2.0 ? 0 : take(stack);
            if (taken == 0)
                continue;
            stack.count = static_cast<uint16_t>(stack.count - taken);
            if (stack.Empty())
                actors.In(hopper.dimension).Spawn().remove(item);
            else
                item.emplace_or_replace<actor::StackChanged>();
            return true;
        }
        return false;
    }
}
