#pragma once
#include "world/inventory/Inventory.hpp"
#include <algorithm>
#include <array>
#include <random>

namespace perlin::server::durability {
    // Each damage point is a separate Unbreaking trial. Armor has the additional
    // 60% unconditional wear chance; other equipment uses 1/(level+1).
    inline int Loss(const ItemStack& item, int amount, bool armor, std::mt19937& rng) {
        if (amount <= 0)
            return 0;
        const int level = std::clamp(item.Enchant(17), 0, 255);
        if (!level)
            return amount;
        const double probability = (armor ? 0.6 : 0.0) + (armor ? 0.4 : 1.0) / (level + 1);
        return std::binomial_distribution<int>(amount, probability)(rng);
    }
    // Only XP picked up from orbs is routed through Mending. A command granting
    // levels or experience does not have this side effect.
    inline int Mend(PlayerInventory& inv, int points, std::mt19937& rng) {
        if (points <= 0)
            return points;
        std::array<ItemStack*, 6> candidates{};
        size_t count = 0;
        const auto add = [&](ItemStack& s) {
            if (!s.Empty() && s.damage > 0 && s.Enchant(26) > 0 && MaxDurability(s.networkId) > 0)
                candidates[count++] = &s;
        };
        add(inv.main[static_cast<size_t>(inv.selected)]);
        add(inv.offhand);
        for (auto& a : inv.armor)
            add(a);
        if (!count)
            return points;
        auto& item = *candidates[std::uniform_int_distribution<size_t>(0, count - 1)(rng)];
        const int repaired =
            static_cast<int>(std::min<int64_t>(item.damage, static_cast<int64_t>(points) * 2));
        item.damage = static_cast<uint16_t>(item.damage - repaired);
        item.stackId = inv.NewStackId();
        return points - (repaired + 1) / 2;
    }
}
