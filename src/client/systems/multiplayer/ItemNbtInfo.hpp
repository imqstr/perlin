#pragma once

#include "client/systems/model/CrossbowState.hpp"
#include "client/systems/model/StoredItem.hpp"
#include "client/systems/multiplayer/BookDocument.hpp"
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace perlin {
    struct ItemNbtInfo {
        bool ok = false;
        int tagCount = 0;
        bool hasDamage = false;
        uint8_t damageTagType = 0;
        int damage = -1;
        bool lockedInSlot = false;
        bool hasColor = false;
        int32_t color = 0;
        std::optional<int64_t> mapId;
        std::string customName;
        std::string chargedItemName;
        int chargedItemCount = 0;
        std::vector<std::pair<int, int>> enchants;
        std::vector<std::pair<int, int>> activeEnchants;
        std::vector<std::string> lore;
        std::vector<StoredItem> contents;
        std::vector<book::Page> bookPages;
        std::string bookTitle, bookAuthor;

        CrossbowState Crossbow(bool registeredProjectile) const;
    };

    ItemNbtInfo ParseItemNbt(const std::vector<uint8_t>& bytes, bool readBook = false);

    // Item-stack NBT uses little-endian tags. Keep unrelated tags byte-for-byte
    // when an authoritative armor update replaces the root Damage int tag.
    bool SetItemNbtDamage(std::vector<uint8_t>& bytes, int16_t damage);
}
