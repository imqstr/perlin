#pragma once
#include "client/systems/input/InputManager.hpp"

#include <bitset>
#include <optional>

namespace perlin::interaction {
    // Presses wait here from the frame that sees them until the next game tick.
    struct QueuedPresses {
        int attack = 0, use = 0, pick = 0, drop = 0, swapHands = 0;
        bool dropsStack = false;
        std::optional<int> hotbarSlot;

        void beginFrame() {
            counted.reset();
        }
        // May run twice in a frame, because touch input adds presses after the ticks.
        void collect(const InputManager& input, bool offhand);
        void clear();

    private:
        bool count(const InputManager& input, Action action, int& presses);

        std::bitset<kActionCount> counted;
    };
}
