#pragma once
#include "util/Nbt.hpp"
#include "world/actor/component/Position.hpp"
#include "world/actor/component/Rotation.hpp"
#include "world/actor/component/Velocity.hpp"
#include "world/inventory/Inventory.hpp"

#include <entt/entity/handle.hpp>
#include <entt/entity/registry.hpp>
#include <optional>
#include <string>

namespace perlin::server::actor {
    bool insideWorld(const Position& position);

    struct SavedTrident {
        Position position;
        Velocity velocity;
        Rotation rotation;
        std::string account;
        ItemStack stack;
        int age = 0, stuckTicks = 0;
        bool stuck = false, returning = false, spent = false;
    };

    // Whether it is a trident that a player can pick up again.
    bool savesTrident(const entt::const_handle& actor);
    nbt::Value saveTrident(const entt::const_handle& trident);
    std::optional<SavedTrident> readTrident(const nbt::Value& saved);
    void restoreTrident(const entt::handle& trident, const SavedTrident& saved);
}
