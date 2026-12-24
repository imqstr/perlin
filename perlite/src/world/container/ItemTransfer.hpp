#pragma once
#include "world/container/Containers.hpp"

namespace perlin::server {
    // Moves items between containers, treating a double chest as one.
    class ItemTransfer {
    public:
        explicit ItemTransfer(Containers& containers) : containers(containers) {}

        // Puts up to `count` of the stack in through a face and tells how many fitted.
        int Insert(BlockContainer& to, const ItemStack& stack, int count, int face);
        void Take(BlockContainer& from, int slot, int count);
        // Moves one item; false when nothing fits.
        bool MoveOne(BlockContainer& from, BlockContainer& to, int face);

    private:
        int InsertHalf(BlockContainer& to, const ItemStack& stack, int count, int face);
        bool MoveFromHalf(BlockContainer& from, BlockContainer& to, int face);

        Containers& containers;
    };
}
