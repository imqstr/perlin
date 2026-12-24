#include "server/level/DroppedItems.hpp"

#include "network/session/GameplayRules.hpp"
#include "network/session/Session.hpp"
#include "plugin/PluginEvents.hpp"
#include "server/level/Dimensions.hpp"
#include "server/player/PlayerList.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace perlin::server {
    DroppedItems::DroppedItems(const Dimensions& dimensions, const PlayerList& players, PluginEvents& events)
        : dimensions(dimensions), players(players), events(events) {}

    void DroppedItems::Spawn(const ItemStack& stack, const Throw& from, int pickupDelay, bool fromFishing) {
        if (stack.Empty())
            return;
        ItemEntity& item = items.emplace_back();
        item.id = nextId++;
        item.stack = stack;
        item.stack.stackId = 0;
        item.x = from.x;
        item.y = from.y;
        item.z = from.z;
        item.vx = from.vx;
        item.vy = from.vy;
        item.vz = from.vz;
        item.pickupDelay = pickupDelay;
        item.fromFishing = fromFishing;
        item.dimension = from.dimension;
        for (Session* s : players.In(from.dimension))
            s->ShowItem(item);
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

    void DroppedItems::Show(Session& to) const {
        for (const ItemEntity& item : items)
            if (item.dimension == to.DimensionId())
                to.ShowItem(item);
    }

    void DroppedItems::Hide(Session& from) const {
        for (const ItemEntity& item : items)
            if (item.dimension == from.DimensionId())
                from.HideItem(item.id);
    }

    bool DroppedItems::Solid(const ItemEntity& item, double x, double y, double z) const {
        const BlockPos at = BlockPos::Containing(item.dimension, x, y, z);
        if (at.y < RangeOf(item.dimension).minY)
            return false;
        const ChunkManager* world = dimensions.Loaded(item.dimension);
        return !world->Column(at.x >> 4, at.z >> 4) || BlockSolid(world->GetBlock(at.x, at.y, at.z));
    }

    void DroppedItems::Move(ItemEntity& it) const {
        it.vy -= 0.04;
        double next = it.y + it.vy;
        it.onGround = false;
        if (it.vy < 0)
            if (const auto landing = gameplay::ItemLanding(it.y, next, [&](int y) {
                    return Solid(it, it.x, y, it.z);
                })) {
                next = *landing;
                it.vy = 0;
                it.onGround = true;
            }
        it.y = next;
        if (!Solid(it, it.x + it.vx, it.y + 0.1, it.z))
            it.x += it.vx;
        else
            it.vx = 0;
        if (!Solid(it, it.x, it.y + 0.1, it.z + it.vz))
            it.z += it.vz;
        else
            it.vz = 0;
        const double friction = it.onGround ? 0.6 * 0.98 : 0.98;
        it.vx *= friction;
        it.vz *= friction;
        it.vy *= 0.98;
    }

    // Clients move the item by its velocity: the position is corrected now and then, and at rest.
    void DroppedItems::SendMotion(ItemEntity& it, const std::vector<Session*>& nearby) const {
        if (!it.unsent)
            return;
        for (Session* s : nearby)
            s->MoveItem(it);
        it.unsent = false;
    }

    bool DroppedItems::PickUp(ItemEntity& it, const std::vector<Session*>& nearby) {
        for (Session* s : nearby) {
            if (s->Spectator() || s->Dead())
                continue;
            const double dx = it.x - s->X(), dy = it.y - (s->Y() - 0.9), dz = it.z - s->Z();
            if (dx * dx + dy * dy + dz * dz > 1.5 * 1.5 || events.ItemPickup(*s, it.stack))
                continue;
            const int left = s->Inventory().Give(it.stack);
            if (left == it.stack.count)
                continue;
            s->SendInventory();
            if (left > 0) {
                it.stack.count = static_cast<uint16_t>(left);
                Refresh(it);
                return false;
            }
            for (Session* viewer : nearby) {
                viewer->TakeItem(it.id, s->Id());
                viewer->HideItem(it.id);
            }
            return true;
        }
        return false;
    }

    void DroppedItems::Refresh(const ItemEntity& item) const {
        for (Session* s : players.In(item.dimension)) {
            s->HideItem(item.id);
            if (!item.stack.Empty())
                s->ShowItem(item);
        }
    }

    void DroppedItems::Tick() {
        if (items.empty())
            return;
        std::array<std::vector<Session*>, kDimensionCount> nearby;
        for (int d = 0; d < kDimensionCount; d++)
            nearby[static_cast<size_t>(d)] = players.In(d);
        for (size_t i = 0; i < items.size(); i++) {
            ItemEntity& it = items[i];
            const auto& viewers = nearby[static_cast<size_t>(it.dimension)];
            const ChunkManager* world = dimensions.Loaded(it.dimension);
            const ChunkPos chunk = BlockPos::Containing(it.dimension, it.x, it.y, it.z).Chunk();
            if (!world || !world->Column(chunk.x, chunk.z))
                continue;
            it.age++;
            const double x = it.x, y = it.y, z = it.z;
            Move(it);
            if (it.age >= 6000 || it.y < RangeOf(it.dimension).minY - 64) {
                for (Session* s : viewers)
                    s->HideItem(it.id);
                it.stack = {};
                continue;
            }
            const bool moved = std::abs(it.x - x) + std::abs(it.y - y) + std::abs(it.z - z) > 0.001;
            it.unsent = it.unsent || moved;
            if (!moved || (it.age + static_cast<int>(it.id)) % 5 == 0)
                SendMotion(it, viewers);
            if (it.age >= it.pickupDelay && PickUp(it, viewers))
                it.stack = {};
        }
        ForgetTaken();
    }

    void DroppedItems::Shove(const Push& push) {
        constexpr double kSize = 0.25;
        for (ItemEntity& it : items) {
            if (it.dimension != push.dimension || !push.Touches(it.x, it.y, it.z, kSize, kSize))
                continue;
            it.x += push.by[0];
            it.y += push.by[1];
            it.z += push.by[2];
            it.unsent = true;
            SendMotion(it, players.In(it.dimension));
        }
    }

    void DroppedItems::ForgetTaken() {
        std::erase_if(items, [](const ItemEntity& e) {
            return e.stack.Empty();
        });
    }

    const std::vector<size_t>* DroppedItems::Over(const BlockPos& block) {
        if (byBlock.empty())
            for (size_t i = 0; i < items.size(); ++i)
                if (const ItemEntity& e = items[i]; !e.stack.Empty()) {
                    const BlockPos at = BlockPos::Containing(e.dimension, e.x, e.y, e.z);
                    byBlock[at].push_back(i);
                    byBlock[at.Down()].push_back(i);
                }
        const auto it = byBlock.find(block);
        return it == byBlock.end() ? nullptr : &it->second;
    }

    void DroppedItems::EndCollecting() {
        if (byBlock.empty())
            return;
        byBlock.clear();
        ForgetTaken();
    }
}
