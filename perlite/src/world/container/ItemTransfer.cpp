#include "world/container/ItemTransfer.hpp"

namespace perlin::server {
    int ItemTransfer::InsertHalf(BlockContainer& to, const ItemStack& stack, int count, int face) {
        const int moved = containers.BehaviourOf(to.kind).Accept(to, stack, count, face, containers.stackIds);
        if (moved > 0)
            containers.MarkChanged(to);
        return moved;
    }

    int ItemTransfer::Insert(BlockContainer& to, const ItemStack& stack, int count, int face) {
        if (!to.partner)
            return InsertHalf(to, stack, count, face);
        BlockContainer* other = containers.Partner(to);
        if (!other)
            return 0;
        const int moved = InsertHalf(to.leads ? to : *other, stack, count, face);
        return moved + InsertHalf(to.leads ? *other : to, stack, count - moved, face);
    }

    void ItemTransfer::Take(BlockContainer& from, int slot, int count) {
        ItemStack& stack = from.slots[static_cast<size_t>(slot)];
        if (stack.count > count) {
            stack.count = static_cast<uint16_t>(stack.count - count);
            stack.stackId = containers.stackIds.Next();
        } else {
            stack = {};
            if (slot == 0)
                containers.BehaviourOf(from.kind).IngredientChanged(from);
        }
        containers.MarkChanged(from);
    }

    bool ItemTransfer::MoveFromHalf(BlockContainer& from, BlockContainer& to, int face) {
        for (const int slot : containers.BehaviourOf(from.kind).Outputs(from))
            if (Insert(to, from.slots[static_cast<size_t>(slot)], 1, face) > 0) {
                Take(from, slot, 1);
                return true;
            }
        return false;
    }

    bool ItemTransfer::MoveOne(BlockContainer& from, BlockContainer& to, int face) {
        if (&from == &to)
            return false;
        if (!from.partner)
            return MoveFromHalf(from, to, face);
        BlockContainer* other = containers.Partner(from);
        return other && (MoveFromHalf(from.leads ? from : *other, to, face) ||
                         MoveFromHalf(from.leads ? *other : from, to, face));
    }
}
