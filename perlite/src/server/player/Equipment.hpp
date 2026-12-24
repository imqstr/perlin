#pragma once
#include "world/inventory/Inventory.hpp"

#include <random>

namespace perlin::server {
    class BlockDigging;
    class PlayerList;
    class Session;

    // While it lives, the player's held item is the one of this hand.
    class HandInUse {
    public:
        HandInUse(PlayerInventory& inventory, bool offhand);
        ~HandInUse();
        HandInUse(const HandInUse&) = delete;
        HandInUse& operator=(const HandInUse&) = delete;

    private:
        PlayerInventory& inventory;
        const bool before;
    };

    // What players hold and wear: choosing it, and wearing it out.
    class Equipment {
    public:
        Equipment(const PlayerList& players, BlockDigging& digging);

        void SelectHotbar(Session& who, int slot);
        void SwapHands(Session& who);
        // Puts the held piece of armour on. False when it is none.
        bool WearHeldArmor(Session& who);

        void DamageHeld(Session& who, int amount);
        void DamageArmor(Session& who, float hit);
        void DamageShield(Session& who, ItemStack& shield, float hit);
        // A block came down: the tool wears and the player tires.
        void AfterMining(Session& who, float hardness);
        void AfterStriking(Session& who);

    private:
        // False when nothing was lost. An item that breaks leaves an empty stack.
        bool Wear(Session& who, ItemStack& item, int amount, bool armor);
        void LetGo(Session& who);

        const PlayerList& players;
        BlockDigging& digging;
        std::mt19937 rng{std::random_device{}()};
    };
}
