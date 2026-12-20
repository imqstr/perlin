#pragma once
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

    inline bool Allowed(std::string_view name, bool parity) {
        if (name.empty())
            return false;
        if (parity)
            return true;
        if (name.starts_with("minecraft:"))
            name.remove_prefix(10);
        else if (name.find(':') != std::string_view::npos)
            return false;
        return name == "shield" || name == "totem_of_undying" || name == "arrow" ||
               name == "spectral_arrow" || name == "tipped_arrow" || name == "firework_rocket" ||
               name == "filled_map" || name == "empty_map" || name == "map";
    }

    inline bool ShieldBlocking(bool parity, bool sneaking, bool shieldEquipped, bool usingShield) {
        return shieldEquipped && (parity ? usingShield : sneaking);
    }
}
