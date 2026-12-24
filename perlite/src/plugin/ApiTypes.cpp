#include "plugin/ApiTypes.hpp"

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

    std::string StateText(const StateValue& v) {
        if (const bool* b = std::get_if<bool>(&v))
            return *b ? "true" : "false";
        if (const int32_t* i = std::get_if<int32_t>(&v))
            return std::to_string(*i);
        return std::get<std::string>(v);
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

    abi::ServerEntity EntityOf(const Mob& m, int dimension) {
        abi::ServerEntity e;
        e.id = m.id;
        e.type = m.kind == 1 ? "minecraft:falling_block" : m.kind == 2 ? "minecraft:tnt" : m.def->id;
        e.dimension = static_cast<abi::Dimension>(dimension);
        e.x = m.x;
        e.y = m.y;
        e.z = m.z;
        e.yaw = m.yaw;
        e.health = m.health;
        e.maxHealth = m.maxHealth > 0 ? m.maxHealth : m.def->health;
        e.baby = m.baby;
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
