#pragma once
#include "world/container/ItemTransfer.hpp"

#include <random>
#include <string>

namespace perlin::server {
    class ActorWorlds;
    class BlockRuleTable;
    class DroppedItems;
    class Fire;
    class Fluids;
    class PlayerList;
    class Portals;

    // Droppers and dispensers fire once when they get power, four ticks later.
    class DropperBehaviour : public StorageBehaviour {
    public:
        DropperBehaviour(const Shape& shape, BlockWorld& blocks, Containers& containers, DroppedItems& items);

        void Run(BlockContainer& c, uint16_t block, bool powered) override;

    protected:
        // Where an item leaves the block.
        struct Nozzle {
            int face;
            BlockPos target;
            double x, y, z;
            std::array<double, 3> way;
        };
        virtual void Fire(BlockContainer& c, int slot, const Nozzle& nozzle);
        void Eject(BlockContainer& c, int slot, const Nozzle& nozzle);
        void Throw(const ItemStack& stack, const Nozzle& nozzle);

        BlockWorld& blocks;
        Containers& containers;
        DroppedItems& items;
        ItemTransfer transfer;
        std::mt19937 rng{std::random_device{}()};
    };

    // A dispenser uses the item: it pours buckets, lights fires, shoots and hatches.
    class DispenserBehaviour final : public DropperBehaviour {
    public:
        DispenserBehaviour(const Shape& shape, BlockWorld& blocks, Containers& containers,
                           DroppedItems& items, const PlayerList& players, ActorWorlds& actors,
                           Fluids& fluids, server::Fire& fire, Portals& portals, const BlockRuleTable& rules);

    protected:
        void Fire(BlockContainer& c, int slot, const Nozzle& nozzle) override;

    private:
        bool FillBucket(BlockContainer& c, int slot, const Nozzle& nozzle);
        bool PourBucket(BlockContainer& c, int slot, const Nozzle& nozzle, bool lava);
        void Replace(BlockContainer& c, int slot, const Nozzle& nozzle, const char* item);
        void Ignite(BlockContainer& c, int slot, const Nozzle& nozzle);
        bool PlaceBox(const ItemStack& box, const Nozzle& nozzle);
        bool Shoot(const std::string& item, const ItemStack& stack, const Nozzle& nozzle);
        void Play(const Nozzle& nozzle, const char* sound) const;

        const PlayerList& players;
        ActorWorlds& actors;
        Fluids& fluids;
        server::Fire& fire;
        Portals& portals;
        const BlockRuleTable& rules;
    };
}
