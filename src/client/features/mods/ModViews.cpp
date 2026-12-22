#include "client/features/mods/ModViews.hpp"
#include "client/systems/model/EntityTracker.hpp"
#include "client/systems/model/HudState.hpp"
#include "client/systems/multiplayer/session/Views.hpp"

#include <tuple>
#include <type_traits>

namespace perlin::mods {
    namespace {
        template <class Stack> abi::Item CopyItem(const Stack& stack, int damage) {
            abi::Item item;
            if (stack.Empty())
                return item;
            item.name = stack.name;
            item.count = stack.count;
            item.aux = stack.aux;
            item.damage = damage;
            item.enchanted = stack.enchanted;
            item.customName = stack.customName;
            for (const auto& [id, level] : stack.enchants)
                item.enchants.emplace_back(id, level);
            item.lore = stack.lore;
            return item;
        }
    }

    abi::Item ToItem(const session::ItemStackInfo& stack) {
        return CopyItem(stack, stack.damage);
    }

    abi::Item ToItem(const ui::HudItem& stack) {
        return CopyItem(stack, stack.maxDamage > 0 ? stack.aux : 0);
    }

    abi::Entity EntitySummary(const entity::Entity& entity) {
        abi::Entity out;
        out.runtimeId = entity.runtimeId;
        out.uniqueId = entity.uniqueId;
        out.type = entity.type;
        out.name = entity.name;
        out.nameTag = entity.nameTag;
        out.uuid = entity.uuid;
        out.x = entity.pos.x;
        out.y = entity.pos.y;
        out.z = entity.pos.z;
        out.yaw = entity.yaw;
        out.pitch = entity.pitch;
        out.headYaw = entity.headYaw;
        out.health = entity.health;
        out.scale = entity.scale;
        out.onGround = entity.onGround;
        out.isPlayer = entity.isPlayer;
        out.isItem = entity.isItem;
        out.isSelf = entity.isSelf;
        out.flags = abi::EntityFlags::from_bits(entity.flags);
        out.itemName = entity.itemName;
        out.itemCount = entity.itemCount;
        out.mainHand = entity.mainHand;
        out.offHand = entity.offHand;
        static_assert(std::extent_v<decltype(entity.armor)> == std::tuple_size_v<decltype(out.armor)>);
        for (size_t slot = 0; slot < out.armor.size(); ++slot)
            out.armor[slot] = entity.armor[slot];
        out.vehicleUid = entity.vehicleUid;
        out.ownerUid = entity.ownerUid;
        out.targetUid = entity.targetUid;
        return out;
    }

    abi::Entity EntityDetails(const entity::Entity& entity) {
        abi::Entity out = EntitySummary(entity);
        out.variant = entity.variant;
        out.markVariant = entity.markVariant;
        out.color = entity.color;
        out.dying = entity.dying;
        const auto health = entity.attributes.find("minecraft:health");
        out.maxHealth = health != entity.attributes.end() ? health->second.max : -1.0f;
        for (const auto& [name, attribute] : entity.attributes)
            out.attributes.push_back({name, attribute.min, attribute.value, attribute.max});
        for (const auto& [key, value] : entity.props)
            out.properties.emplace_back(key, value);
        for (const auto& [key, text] : entity.propText)
            out.propertyText.emplace_back(key, text);
        return out;
    }
}
