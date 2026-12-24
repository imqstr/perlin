#include "world/actor/storage/TridentStorage.hpp"

#include "world/actor/component/Components.hpp"
#include "world/actor/projectile/ProjectileRules.hpp"
#include "world/inventory/Inventory.hpp"
#include "world/inventory/ItemNbt.hpp"
#include "world/level/block/BlockCatalog.hpp"

#include <algorithm>
#include <cmath>
#include <optional>

namespace perlin::server::actor {
    namespace {
        constexpr int kImpaling = 29, kLoyalty = 31;

        bool isTrident(const ItemStack& stack) {
            const auto* item = BlockCatalog::Instance().ItemById(stack.networkId);
            return stack.count == 1 && item && item->name == "minecraft:trident";
        }

        nbt::Value real(double number) {
            auto value = nbt::Value::Make(nbt::Double);
            value.real = number;
            return value;
        }
    }

    bool savesTrident(const entt::const_handle& actor) {
        const auto* kept = actor.try_get<Recoverable>();
        return kept && actor.all_of<Trident>() && isTrident(kept->stack) &&
               !actor.get<Shooter>().account.empty();
    }

    nbt::Value saveTrident(const entt::const_handle& trident) {
        const auto& position = trident.get<Position>();
        const auto& velocity = trident.get<Velocity>();
        const auto& rotation = trident.get<Rotation>();
        const auto& state = trident.get<Trident>();
        const auto* stuck = trident.try_get<Stuck>();
        auto value = nbt::Value::Make(nbt::Compound);
        value.SetLong("UniqueId", static_cast<int64_t>(trident.get<ActorId>().value));
        value.SetString("Owner", trident.get<Shooter>().account);
        value.Set("Item", ItemToNbt(trident.get<Recoverable>().stack, 0));
        value.Set("X", real(position.x));
        value.Set("Y", real(position.y));
        value.Set("Z", real(position.z));
        value.Set("VX", real(velocity.x));
        value.Set("VY", real(velocity.y));
        value.Set("VZ", real(velocity.z));
        value.SetFloat("Yaw", rotation.yaw);
        value.SetFloat("Pitch", rotation.pitch);
        value.SetInt("Age", trident.get<Age>().ticks);
        value.SetInt("StuckTicks", stuck ? stuck->ticks : 0);
        value.SetByte("Stuck", stuck != nullptr);
        value.SetByte("Returning", state.returning);
        value.SetByte("Spent", state.spent);
        return value;
    }

    std::optional<SavedTrident> readTrident(const nbt::Value& saved) {
        SavedTrident out;
        const auto* item = saved.Find("Item");
        if (!item || item->type != nbt::Compound || item->Int("Count") != 1 ||
            !ItemFromNbt(*item, nullptr, out.stack) || !isTrident(out.stack)) {
            return std::nullopt;
        }
        out.account = saved.String("Owner");
        out.position = {saved.Real("X", NAN), saved.Real("Y", NAN), saved.Real("Z", NAN)};
        out.velocity = {saved.Real("VX", NAN), saved.Real("VY", NAN), saved.Real("VZ", NAN)};
        const auto slow = [](double speed) {
            return std::isfinite(speed) && std::abs(speed) <= 32;
        };
        if (out.account.empty() || out.account.size() > 256 || !insideWorld(out.position) ||
            !slow(out.velocity.x) || !slow(out.velocity.y) || !slow(out.velocity.z)) {
            return std::nullopt;
        }
        const auto angle = [&](const char* field) {
            const double degrees = saved.Real(field, 0);
            return std::isfinite(degrees) ? static_cast<float>(std::clamp(degrees, -360.0, 360.0)) : 0.0f;
        };
        const auto ticks = [&](const char* field) {
            return static_cast<int>(std::clamp<int64_t>(saved.Int(field), 0, 1200));
        };
        out.rotation.yaw = out.rotation.headYaw = angle("Yaw");
        out.rotation.pitch = angle("Pitch");
        out.age = ticks("Age");
        out.stuckTicks = ticks("StuckTicks");
        out.stuck = saved.Int("Stuck") != 0;
        out.returning = saved.Int("Returning") != 0;
        out.spent = saved.Int("Spent") != 0;
        return out;
    }

    void restoreTrident(const entt::handle& trident, const SavedTrident& saved) {
        trident.get<Velocity>() = saved.velocity;
        trident.get<Rotation>() = saved.rotation;
        trident.get<Age>().ticks = saved.age;
        trident.emplace<Shooter>(uint64_t{0}, saved.account);
        trident.emplace<Recoverable>(saved.stack);
        trident.get<ImpactDamage>().fixed = projectile_rules::TridentThrowDamage;
        trident.get<Trident>() = {std::clamp(saved.stack.Enchant(kLoyalty), 0, 3),
                                  std::clamp(saved.stack.Enchant(kImpaling), 0, 5), saved.returning,
                                  saved.spent};
        if (saved.stuck) {
            trident.emplace<Stuck>(saved.stuckTicks);
        }
    }
}
