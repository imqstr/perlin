#include "plugin/ApiTypes.hpp"

#include "world/actor/BlockShape.hpp"
#include "world/actor/component/Components.hpp"
#include "world/level/block/BlockCatalog.hpp"

#include <algorithm>
#include <charconv>
#include <cstdio>

namespace perlin::server::api {
    std::string FullName(const std::string& name) {
        return name.contains(':') ? name : "minecraft:" + name;
    }

    std::string NumberText(double value) {
        char text[32];
        std::snprintf(text, sizeof text, "%.6g", value);
        return text;
    }

    StateValue ParseState(const std::string& s) {
        if (s == "true")
            return true;
        if (s == "false")
            return false;
        int32_t n = 0;
        const auto [end, ec] = std::from_chars(s.data(), s.data() + s.size(), n);
        if (ec == std::errc() && end == s.data() + s.size() && !s.empty())
            return n;
        return s;
    }

    abi::ServerItem ItemOf(const ItemStack& s) {
        abi::ServerItem out;
        if (s.Empty())
            return out;
        const CatalogItem* item = BlockCatalog::Instance().ItemById(s.networkId);
        out.name = item ? item->name : std::string();
        out.count = s.count;
        out.damage = s.damage;
        return out;
    }

    std::optional<ItemStack> StackOf(const abi::ServerItem& item) {
        if (item.name.empty() || item.count == 0)
            return ItemStack{};
        const CatalogItem* c = BlockCatalog::Instance().ItemByName(FullName(item.name));
        if (!c)
            return std::nullopt;
        ItemStack s;
        s.networkId = c->networkId;
        s.count = static_cast<uint16_t>(std::min<uint32_t>(item.count, 255));
        s.damage = static_cast<uint16_t>(std::min<uint32_t>(item.damage, 65535));
        return s;
    }

    abi::ServerEntity EntityOf(const entt::handle& actor, int dimension) {
        const auto& at = actor.get<actor::Position>();
        const auto& health = actor.get<actor::Health>();
        abi::ServerEntity e;
        e.id = actor.get<actor::ActorId>().value;
        e.type = actor.get<actor::Definition>().def->id;
        e.dimension = static_cast<abi::Dimension>(dimension);
        e.x = at.x;
        e.y = at.y;
        e.z = at.z;
        e.yaw = actor.get<actor::Rotation>().yaw;
        e.health = health.current;
        e.maxHealth = health.max;
        e.baby = actor.all_of<actor::Baby>();
        return e;
    }

    abi::BlockInfo InfoOf(uint16_t block) {
        abi::BlockInfo info;
        info.loaded = true;
        info.name = BlockRegistry::Instance().Name(block);
        info.runtimeId = static_cast<uint32_t>(BlockRegistry::Instance().Hash(block));
        info.liquid = BlockLiquid(block) ? 1u : 0u;
        for (const auto& [key, value] : BlockRegistry::Instance().States(block))
            info.states.emplace_back(key, StateText(value));
        return info;
    }
}
