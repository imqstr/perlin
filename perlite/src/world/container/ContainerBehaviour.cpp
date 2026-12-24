#include "world/container/ContainerBehaviour.hpp"

#include <algorithm>
#include <cmath>
#include <numeric>

namespace perlin::server {
    int ContainerBehaviour::Accept(BlockContainer& c, const ItemStack& stack, int count, int face,
                                   StackIds& ids) {
        const std::vector<int> slots = Inputs(c, stack, face);
        int left = stack.Empty() ? 0 : count;
        const int offered = left;
        // Stacks that are there grow first.
        for (const bool empty : {false, true})
            for (const int slot : slots) {
                ItemStack& there = c.slots[static_cast<size_t>(slot)];
                if (left == 0)
                    break;
                if (there.Empty() != empty || (!empty && !there.Same(stack)))
                    continue;
                const int had = empty ? 0 : there.count;
                const int moved = std::min(left, Limit(slot, stack.networkId) - had);
                if (moved <= 0)
                    continue;
                there = stack;
                there.count = static_cast<uint16_t>(had + moved);
                there.stackId = ids.Next();
                left -= moved;
            }
        return offered - left;
    }

    int ContainerBehaviour::Reading(const BlockContainer& c) const {
        double filled = 0;
        for (const ItemStack& stack : c.slots)
            if (!stack.Empty())
                filled +=
                    std::min(1.0, static_cast<double>(stack.count) / std::max(1, MaxStack(stack.networkId)));
        return filled > 0
                   ? 1 + static_cast<int>(std::floor(14 * filled / static_cast<double>(c.slots.size())))
                   : 0;
    }

    std::vector<int> StorageBehaviour::Outputs(const BlockContainer& c) const {
        std::vector<int> slots(c.slots.size());
        std::iota(slots.begin(), slots.end(), 0);
        return slots;
    }

    std::vector<int> StorageBehaviour::Inputs(const BlockContainer& c, const ItemStack&, int) const {
        return Outputs(c);
    }
}
