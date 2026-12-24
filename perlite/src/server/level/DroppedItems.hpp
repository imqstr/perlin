#pragma once
#include "server/level/Push.hpp"
#include "world/actor/item/ItemEntity.hpp"
#include "world/level/BlockPos.hpp"

#include <deque>
#include <random>
#include <unordered_map>
#include <vector>

namespace perlin::server {
    class Dimensions;
    class PlayerList;
    class PluginEvents;
    class Session;

    // The items that lie in the world.
    class DroppedItems {
    public:
        struct Throw {
            int dimension = 0;
            double x = 0, y = 0, z = 0;
            double vx = 0, vy = 0, vz = 0;
        };

        DroppedItems(const Dimensions& dimensions, const PlayerList& players, PluginEvents& events);

        void Spawn(const ItemStack& stack, const Throw& from, int pickupDelay = 10, bool fromFishing = false);
        // The player drops the stack the way they look. A plugin can give it back to them.
        void SpawnFrom(Session& by, ItemStack stack, bool askPlugins = true);
        void Tick();
        void Shove(const Push& push);
        void Show(Session& to) const;
        void Hide(Session& from) const;

        const std::deque<ItemEntity>& All() const {
            return items;
        }
        // Takes up to `count` of an item that lies over the block, for a hopper that offers `take`
        // the stack and gets back how many went in.
        template <class Take> bool CollectOver(const BlockPos& hopper, Take&& take);
        // Ends a round of CollectOver.
        void EndCollecting();

    private:
        void ForgetTaken();
        bool Solid(const ItemEntity& item, double x, double y, double z) const;
        void Move(ItemEntity& item) const;
        void SendMotion(ItemEntity& item, const std::vector<Session*>& nearby) const;
        // True when nothing is left of it.
        bool PickUp(ItemEntity& item, const std::vector<Session*>& nearby);
        void Refresh(const ItemEntity& item) const;
        const std::vector<size_t>* Over(const BlockPos& block);

        const Dimensions& dimensions;
        const PlayerList& players;
        PluginEvents& events;
        std::mt19937 rng{std::random_device{}()};
        std::deque<ItemEntity> items; // a plugin may add one while another is looked at
        std::unordered_map<BlockPos, std::vector<size_t>, BlockPosHash> byBlock;
        uint64_t nextId = 1'000'000;
    };

    template <class Take> bool DroppedItems::CollectOver(const BlockPos& hopper, Take&& take) {
        const auto* over = Over(hopper);
        for (size_t i = 0; over && i < over->size(); i++) {
            const size_t index = (*over)[i];
            if (items[index].stack.Empty() || items[index].y < hopper.y + 0.50 ||
                items[index].y > hopper.y + 2.0)
                continue;
            const int taken = take(items[index].stack);
            if (taken == 0)
                continue;
            items[index].stack.count = static_cast<uint16_t>(items[index].stack.count - taken);
            Refresh(items[index]);
            return true;
        }
        return false;
    }
}
