#pragma once
#include "client/systems/multiplayer/session/InventoryActions.hpp"
#include "client/systems/multiplayer/session/Views.hpp"

namespace perlin::session {
    struct CarriedItems {
        // The item in the hand that acts.
        const ItemStackInfo& Held() const;
        bool ChestOpen() const;
        bool ContainerJustOpened() const;
        int WaterWalkSpeedEnchant(int depthStrider) const;
        int SoulSpeedEnchant() const;
        int SwiftSneakEnchant() const;

        void SelectSlot(int slot);
        bool TakeWorkbenchOpened();
        bool TakeChestOpened();

        InventoryView inventory;
        CreativeCatalog creative;
        InventoryWindow window;
        bool useOffhand = false;
        bool attackOffhand = false;
        // A Bedrock server can let the off hand do what the main hand does.
        bool offhandParity = false;
    };
}
