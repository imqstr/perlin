#include "client/systems/resources/ServerBlocks.hpp"
#include "client/systems/multiplayer/HudItemConvert.hpp"

#include "client/systems/sprites/ItemData.hpp"

#include <algorithm>

namespace perlin {
    ui::HudItem ToHudItem(const GameSession::ItemStackInfo& info) {
        ui::HudItem item;
        UpdateHudItem(item, info);
        return item;
    }

    void UpdateHudItem(ui::HudItem& item, const GameSession::ItemStackInfo& info) {
        if (info.Empty()) {
            item = {};
            return;
        }
        item.name = info.name;
        item.count = info.count;
        item.blockRuntimeId = info.blockRuntimeId;
        item.enchanted = info.enchanted;
        item.customName = info.customName;
        item.headTexture = info.headTexture;
        item.hasColor = info.hasColor;
        item.color = info.color;
        item.nbtTags = info.nbtTags;
        item.enchants = info.enchants;
        item.crossbow = info.crossbow;
        item.mapId = info.mapId;
        item.lore = info.lore;
        item.canDestroy = info.canDestroy;
        item.canPlaceOn = info.canPlaceOn;
        item.maxDamage = ui::MaxDurability(info.name);
        if (info.name.contains(':') && !info.name.starts_with("minecraft:")) {
            CustomItemDef custom;
            if (ServerBlocks::Instance().Item(info.name, custom) && custom.maxDurability)
                item.maxDamage = custom.maxDurability;
        }
        item.aux = item.maxDamage > 0 ? std::clamp(info.damage, 0, item.maxDamage) : info.aux;
    }
}
