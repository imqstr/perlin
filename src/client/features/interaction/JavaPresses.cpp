#include "client/features/interaction/JavaPresses.hpp"

#include <algorithm>

namespace perlin::interaction {
    bool QueuedPresses::count(const InputManager& input, Action action, int& presses) {
        constexpr int limit = 8;
        const auto bit = static_cast<size_t>(action);
        if (!input.Pressed(action) || counted.test(bit)) {
            return false;
        }
        counted.set(bit);
        presses = std::min(presses + 1, limit);
        return true;
    }

    void QueuedPresses::collect(const InputManager& input, bool offhand) {
        count(input, Action::Attack, attack);
        count(input, Action::Use, use);
        count(input, Action::PickBlock, pick);
        if (offhand) {
            count(input, Action::SwapOffhand, swapHands);
        }
        if (count(input, Action::Drop, drop)) {
            dropsStack = input.PressedWithControl(Action::Drop);
        }
    }

    void QueuedPresses::clear() {
        attack = use = pick = drop = swapHands = 0;
        hotbarSlot.reset();
    }
}
