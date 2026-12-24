#pragma once

namespace perlin::java::creative {
    inline constexpr int kSearchTab = 5;
    inline constexpr int kInventoryTab = 11;
    inline constexpr int kTabCount = 12;

    // Item indices refer to the unfiltered catalog. Hotbar indices are local
    // to the bar, whereas player slots already use container numbering.
    enum TargetKind : int {
        Panel = 0,
        Outside = 1,
        CatalogItem = 2,
        Hotbar = 3,
        PlayerSlot = 4,
        Destroy = 5
    };
    enum ClickMode : int { Pickup = 0, QuickMove = 1, Swap = 2, Clone = 3, Drop = 4, QuickCraft = 5 };

    inline constexpr int kOutsideSlot = -999;
    inline constexpr int kFirstArmorSlot = 5;
    inline constexpr int kHotbarSize = 9;
    inline constexpr int kMainSize = 27;
    inline constexpr int kFirstHotbarSlot = 36;
    inline constexpr int kOffhandSlot = 45;
    inline constexpr int kCatalogSlots = 45;
}
