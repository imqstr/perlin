#pragma once
#include <cstdint>
#include <string>

namespace perlin::interaction {
    enum class Hand : uint8_t { Main, Off };

    // The item that the use button works with. An empty hand has no name.
    struct HeldItem {
        std::string name;
        int slot = 0;
        Hand hand = Hand::Main;

        bool empty() const {
            return name.empty();
        }
        // The hotbar selection does not replace an item in the other hand.
        bool continues(const HeldItem& used) const {
            return !empty() && name == used.name && hand == used.hand &&
                   (hand == Hand::Off || slot == used.slot);
        }
    };
}
