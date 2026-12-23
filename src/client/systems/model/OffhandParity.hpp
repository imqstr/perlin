#pragma once
#include "world/item/Items.hpp"

#include <string>
#include <string_view>

namespace perlin::offhand {
    inline bool IsParityExperiment(std::string_view name) {
        std::string key;
        for (char c : name) {
            if (c == '_' || c == '-' || c == ' ')
                continue;
            key += static_cast<char>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
        }
        return key == "offhand" || key == "offhandparity" || key == "offhandparityexperiment" ||
               key == "experimentaloffhand";
    }

    constexpr bool Allowed(std::string_view name, bool parity) {
        return !name.empty() && (parity || items::find(name).allowedInOffhand);
    }

    inline bool ShieldBlocking(bool parity, bool sneaking, bool shieldEquipped, bool usingShield) {
        return shieldEquipped && (parity ? usingShield : sneaking);
    }
}
