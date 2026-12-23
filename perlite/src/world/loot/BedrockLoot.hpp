#pragma once
#include "world/inventory/Inventory.hpp"
#include <optional>
#include <random>
#include <string>
#include <string_view>

namespace perlin::server::bedrockloot {
    // A separate evaluator: Bedrock's conditions/functions and legacy auxiliary
    // values are not interchangeable with Java loot-table modifiers.
    struct Context {
        bool killedByPlayer = false, killedByPet = false, burning = false, baby = false;
        int difficulty = 2, looting = 0, luck = 0, color = 0, variant = -1, markVariant = -1;
        float explosionRadius = 0;
        std::string entity, killer, vehicle;
    };
    struct Coverage {
        size_t read = 0, supported = 0;
    };
    Coverage Load(const std::string& pack);
    bool Supported(std::string_view key);
    // nullopt means absent/unsupported, not an empty successful loot roll.
    // On failure the caller's RNG is unchanged and no partial output escapes.
    std::optional<std::vector<ItemStack>> Roll(std::string_view key, const Context&, std::mt19937&);
    // Keep the plugin loot override API authoritative over built-in/pack data.
    void OverrideLegacy(std::string_view key, bool active);
    bool LegacyOverride(std::string_view key);
    std::string EntityTable(std::string_view id, bool sheared, int size, int variant);
}
