#pragma once
#include "world/actor/ActorManager.hpp"
#include "world/inventory/ItemNbt.hpp"
#include "world/level/block/BlockCatalog.hpp"
#include <algorithm>
#include <cmath>
#include <optional>

namespace perlin::server::projectile_storage {
    inline bool IsTrident(const ItemStack& item) {
        const auto* entry = BlockCatalog::Instance().ItemById(item.networkId);
        return item.count == 1 && entry && entry->name == "minecraft:trident";
    }
    inline bool Saveable(const Mob& m) {
        return m.projectile && m.shot == projectile::Trident && m.canPickup && m.carriedItem &&
               IsTrident(*m.carriedItem) && !m.projectileOwner.empty();
    }
    inline nbt::Value Encode(const Mob& m) {
        auto v = nbt::Value::Make(nbt::Compound);
        v.SetLong("UniqueId", static_cast<int64_t>(m.id));
        v.SetString("Owner", m.projectileOwner);
        v.Set("Item", ItemToNbt(*m.carriedItem, 0));
        const auto real = [&](const char* key, double n) {
            auto d = nbt::Value::Make(nbt::Double);
            d.real = n;
            v.Set(key, std::move(d));
        };
        real("X", m.x);
        real("Y", m.y);
        real("Z", m.z);
        real("VX", m.vx);
        real("VY", m.vy);
        real("VZ", m.vz);
        v.SetFloat("Yaw", m.yaw);
        v.SetFloat("Pitch", m.pitch);
        v.SetInt("Age", m.age);
        v.SetInt("StuckTicks", m.burnTicks);
        v.SetByte("Stuck", m.stuck);
        v.SetByte("Returning", m.returning);
        v.SetByte("Spent", m.spent);
        return v;
    }
    inline std::optional<Mob> Decode(const nbt::Value& v) {
        if (v.type != nbt::Compound)
            return std::nullopt;
        const auto* id = v.Find("UniqueId");
        const auto* tag = v.Find("Item");
        ItemStack item;
        if (!id || id->type != nbt::Long || id->integer < 0 || !tag || tag->type != nbt::Compound ||
            tag->Int("Count") != 1 || !ItemFromNbt(*tag, nullptr, item) || !IsTrident(item))
            return std::nullopt;
        Mob m;
        m.id = static_cast<uint64_t>(id->integer);
        m.projectileOwner = v.String("Owner");
        if (m.projectileOwner.empty() || m.projectileOwner.size() > 256)
            return std::nullopt;
        m.x = v.Real("X", NAN);
        m.y = v.Real("Y", NAN);
        m.z = v.Real("Z", NAN);
        m.vx = v.Real("VX", NAN);
        m.vy = v.Real("VY", NAN);
        m.vz = v.Real("VZ", NAN);
        if (!std::isfinite(m.x) || !std::isfinite(m.y) || !std::isfinite(m.z) || std::abs(m.x) > 30000000 ||
            std::abs(m.z) > 30000000 || std::abs(m.y) > 4096 || !std::isfinite(m.vx) ||
            !std::isfinite(m.vy) || !std::isfinite(m.vz) || std::abs(m.vx) > 32 || std::abs(m.vy) > 32 ||
            std::abs(m.vz) > 32)
            return std::nullopt;
        const auto angle = [&](const char* key) {
            const double n = v.Real(key, 0);
            return std::isfinite(n) ? static_cast<float>(std::clamp(n, -360., 360.)) : 0.f;
        };
        m.yaw = m.headYaw = angle("Yaw");
        m.pitch = angle("Pitch");
        m.age = static_cast<int>(std::clamp<int64_t>(v.Int("Age"), 0, 1200));
        m.burnTicks = static_cast<int>(std::clamp<int64_t>(v.Int("StuckTicks"), 0, 1200));
        m.stuck = v.Int("Stuck") != 0;
        m.returning = v.Int("Returning") != 0;
        m.spent = v.Int("Spent") != 0;
        m.kind = actorkind::Projectile;
        m.shot = projectile::Trident;
        m.projectile = true;
        m.persistent = true;
        m.canPickup = true;
        m.health = 1;
        m.fixedDamage = 8;
        m.loyalty = std::clamp(item.Enchant(31), 0, 3);
        m.impaling = std::clamp(item.Enchant(29), 0, 5);
        m.carriedItem = std::make_shared<ItemStack>(std::move(item));
        return m;
    }
}
