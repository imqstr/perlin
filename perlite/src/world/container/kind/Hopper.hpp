#pragma once
#include "world/container/ItemTransfer.hpp"

namespace perlin::server {
    // Takes from above and gives to where it points, one item every eight ticks.
    class HopperBehaviour final : public StorageBehaviour {
    public:
        HopperBehaviour(BlockWorld& blocks, Containers& containers, DroppedItems& items);

        void Run(BlockContainer& c, uint16_t block, bool powered) override;
        int Accept(BlockContainer& c, const ItemStack& stack, int count, int face, StackIds& ids) override;
        void Save(const BlockContainer& c, nbt::Value& out) const override;
        void Load(BlockContainer& c, const nbt::Value& in) const override;

    private:
        bool Collect(BlockContainer& c);

        BlockWorld& blocks;
        Containers& containers;
        DroppedItems& items;
        ItemTransfer transfer;
    };
}
