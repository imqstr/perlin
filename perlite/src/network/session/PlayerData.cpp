#include "network/session/Session.hpp"
#include "server/Server.hpp"
#include "server/player/component/Air.hpp"
#include "server/player/component/Experience.hpp"
#include "server/player/component/Food.hpp"
#include "server/player/component/Health.hpp"
#include "server/player/component/LookChanged.hpp"
#include "server/player/component/SpawnPoint.hpp"
#include "util/Strings.hpp"
#include "world/inventory/ItemNbt.hpp"

namespace perlin::server {
    namespace {
        nbt::Value FloatList(std::initializer_list<float> values) {
            nbt::Value list = nbt::Value::Make(nbt::List);
            list.listType = nbt::Float;
            for (float f : values) {
                nbt::Value v = nbt::Value::Make(nbt::Float);
                v.real = f;
                list.list.push_back(v);
            }
            return list;
        }
    }

    std::string Session::StorageId() const {
        if (!xuid.empty())
            return xuid;
        return "name_" + str::Lower(name);
    }

    nbt::Value Session::SaveState() const {
        nbt::Value root = nbt::Value::Make(nbt::Compound);
        root.Set("Pos", FloatList({static_cast<float>(posX), static_cast<float>(posY - kEyeHeight),
                                   static_cast<float>(posZ)}));
        root.Set("Rotation", FloatList({yaw, pitch}));
        root.SetInt("DimensionId", dimension);
        root.SetInt("PlayerGameMode", GameMode());
        root.SetFloat("Health", Health());
        root.SetInt("Food", Food());
        root.SetFloat("Saturation", Saturation());
        root.SetFloat("Exhaustion", Get<player::Food>().exhaustion);
        root.SetInt("PlayerLevel", XpLevel());
        root.SetFloat("PlayerLevelProgress", XpProgress());
        root.SetInt("XpTotal", Get<player::Experience>().total);
        root.SetInt("SelectedInventorySlot", inventory.selected);
        root.SetShort("Air", static_cast<int16_t>(Get<player::Air>().ticks));
        root.SetByte("Dead", Dead() ? 1 : 0);
        if (const auto* spawn = Find<player::SpawnPoint>()) {
            root.SetInt("SpawnX", spawn->x);
            root.SetInt("SpawnY", spawn->y);
            root.SetInt("SpawnZ", spawn->z);
        }
        root.Set("Inventory", ItemListToNbt(inventory.main));
        root.Set("Armor", ItemListToNbt(inventory.armor));
        root.Set("EnderChestInventory", ItemListToNbt(inventory.enderChest));
        root.Set("Offhand", ItemListToNbt(std::span<const ItemStack>(&inventory.offhand, 1)));
        root.SetString("PerliteName", name);
        return root;
    }

    void Session::LoadState(const nbt::Value& root) {
        if (const nbt::Value* pos = root.Find("Pos"); pos && pos->list.size() == 3) {
            posX = pos->list[0].real;
            posY = pos->list[1].real + kEyeHeight;
            posZ = pos->list[2].real;
        }
        if (const nbt::Value* rot = root.Find("Rotation"); rot && rot->list.size() == 2) {
            yaw = static_cast<float>(rot->list[0].real);
            pitch = static_cast<float>(rot->list[1].real);
        }
        const int dim = static_cast<int>(root.Int("DimensionId", kOverworld));
        dimension = server.dimensions.Valid(dim) ? dim : kOverworld;
        if (!server.config.forceGamemode) {
            const int mode = static_cast<int>(root.Int("PlayerGameMode", GameMode()));
            if (mode == 0 || mode == 1 || mode == 2 || mode == 6)
                Get<player::GameMode>().id = mode;
        }
        auto& health = Get<player::Health>();
        health.value = static_cast<float>(root.Real("Health", health.value));
        if (health.value <= 0.0f)
            health.value = 20.0f;
        auto& food = Get<player::Food>();
        food.level = static_cast<int>(root.Int("Food", food.level));
        food.saturation = static_cast<float>(root.Real("Saturation", food.saturation));
        food.exhaustion = static_cast<float>(root.Real("Exhaustion", food.exhaustion));
        auto& xp = Get<player::Experience>();
        xp.level = static_cast<int>(root.Int("PlayerLevel", xp.level));
        xp.progress = static_cast<float>(root.Real("PlayerLevelProgress", xp.progress));
        xp.total = static_cast<int>(root.Int("XpTotal", xp.total));
        inventory.selected = std::clamp(static_cast<int>(root.Int("SelectedInventorySlot", 0)), 0, 8);
        auto& air = Get<player::Air>();
        air.ticks = static_cast<int>(root.Int("Air", air.ticks));
        Put<player::LookChanged>();
        if (root.Find("SpawnX"))
            Put(player::SpawnPoint{static_cast<int>(root.Int("SpawnX")), static_cast<int>(root.Int("SpawnY")),
                                   static_cast<int>(root.Int("SpawnZ"))});
        ItemListFromNbt(root.Find("Inventory"), &inventory, inventory.main);
        ItemListFromNbt(root.Find("Armor"), &inventory, inventory.armor);
        ItemListFromNbt(root.Find("EnderChestInventory"), &inventory, inventory.enderChest);
        ItemListFromNbt(root.Find("Offhand"), &inventory, std::span<ItemStack>(&inventory.offhand, 1));
    }
}
