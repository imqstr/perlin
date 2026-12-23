#pragma once
#include <algorithm>
#include <array>

namespace perlin {
    template <class Item> struct EquipmentSnapshot {
        std::array<Item, 9> hotbar;
        Item offhand;
        std::array<Item, 4> armor;
        int selected = 0;
    };

    // Copies all metadata of the stacks, not only their item IDs and counts.
    template <class Item, class Inventory>
    void CopyEquipmentInto(const Inventory& source, EquipmentSnapshot<Item>& out) {
        std::copy_n(source.hotbar, 9, out.hotbar.begin());
        out.offhand = source.offhand;
        std::copy_n(source.armor, 4, out.armor.begin());
        out.selected = source.selected;
    }
    template <class Item, class Inventory> EquipmentSnapshot<Item> CopyEquipment(const Inventory& source) {
        EquipmentSnapshot<Item> out;
        CopyEquipmentInto(source, out);
        return out;
    }
    template <class Item, class Inventory> std::array<Item, 4> CopyArmor(const Inventory& source) {
        std::array<Item, 4> out;
        std::copy_n(source.armor, 4, out.begin());
        return out;
    }
}
