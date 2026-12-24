#pragma once

#include "client/systems/attachable/BonePattern.hpp"
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace perlin::entity::policy {
    constexpr bool ArmorCoversSkinLayer(std::string_view bone, bool helmet, bool chestplate, bool leggings,
                                        bool boots) {
        if (bone == "hat")
            return helmet;
        if (bone == "leftsleeve" || bone == "rightsleeve")
            return chestplate;
        if (bone == "jacket")
            return chestplate || leggings;
        if (bone == "leftpants" || bone == "rightpants")
            return leggings || boots;
        return false;
    }
    // The bones of a skin can move the armor of each slot with a locator.
    struct ArmorLocator {
        int slot;
        const char* bone;
        const char* name;
    };
    inline constexpr ArmorLocator armorLocators[] = {
        {0, "head", "armor_offset.helmet"},        {1, "body", "armor_offset.chestplate"},
        {1, "leftarm", "armor_offset.left_arm"},   {1, "rightarm", "armor_offset.right_arm"},
        {2, "body", "armor_offset.leggings"},      {2, "leftleg", "armor_offset.left_leg"},
        {2, "rightleg", "armor_offset.right_leg"}, {3, "leftleg", "armor_offset.left_boot"},
        {3, "rightleg", "armor_offset.right_boot"}};

    // Young mobs with a body of their own wear armor cut for it.
    struct BabyArmor {
        std::string geometry, texture;
    };
    inline std::optional<BabyArmor> BabyArmorFor(int slot, std::string_view texture) {
        static constexpr const char* pieces[] = {"helmet", "chestplate", "leggings", "boots"};
        static constexpr std::pair<std::string_view, std::string_view> renamed[] = {
            {"chain", "chainmail"}, {"turtle", "turtle_scute"}};
        constexpr std::string_view folder = "textures/models/armor/";
        if (!texture.starts_with(folder) || !(texture.ends_with("_1") || texture.ends_with("_2")))
            return std::nullopt;
        std::string_view material = texture.substr(folder.size());
        material.remove_suffix(2);
        for (const auto& [adult, baby] : renamed)
            if (material == adult)
                material = baby;
        return BabyArmor{std::string("geometry.humanoid.baby.armor.") + pieces[slot],
                         std::string(folder).append(material).append("_baby")};
    }

    inline bool ClassicName(std::string_view name) {
        return name.empty() || name == "geometry.humanoid.custom" || name == "geometry.humanoid.customSlim";
    }
}
