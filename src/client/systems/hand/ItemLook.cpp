#include "client/systems/hand/ItemLook.hpp"

#include "client/systems/sprites/ItemData.hpp"

#include <array>
#include <string_view>
#include <unordered_map>

namespace perlin::hand {
    namespace {
        constexpr ItemLook of(ItemKind kind) {
            return {.kind = kind};
        }
        constexpr ItemLook tool{.tool = true, .grip = HeldGrip::Tool};
        constexpr ItemLook rod{.tool = true, .rod = true, .grip = HeldGrip::Rod};
        constexpr ItemLook layer{.low = true};

        const std::unordered_map<std::string_view, ItemLook> looks{
            {"bow", of(ItemKind::Bow)},
            {"crossbow", of(ItemKind::Crossbow)},
            {"trident", of(ItemKind::Trident)},
            {"shield", of(ItemKind::Shield)},
            {"filled_map", of(ItemKind::Map)},
            {"spyglass", of(ItemKind::Spyglass)},
            {"goat_horn", of(ItemKind::GoatHorn)},
            {"brush", of(ItemKind::Brush)},
            {"arrow", {.grip = HeldGrip::Arrow}},
            {"totem_of_undying", {.grip = HeldGrip::Totem}},
            {"snow_layer", layer},
            {"moss_carpet", {}},
            {"pale_moss_carpet", {}},
            {"player_head", of(ItemKind::Skull)},
            {"skeleton_skull", of(ItemKind::Skull)},
            {"wither_skeleton_skull", of(ItemKind::Skull)},
            {"zombie_head", of(ItemKind::Skull)},
            {"creeper_head", of(ItemKind::Skull)},
            {"skull", of(ItemKind::Skull)},
            {"stick", tool},
            {"blaze_rod", tool},
            {"breeze_rod", tool},
            {"bone", tool},
            {"mace", tool},
            {"debug_stick", tool},
            {"fishing_rod", rod},
            {"carrot_on_a_stick", rod},
            {"warped_fungus_on_a_stick", rod},
        };

        // Server packs name their tools the same way.
        constexpr std::array<std::pair<std::string_view, ItemLook>, 8> families{{
            {"_sword", {.tool = true, .sword = true, .grip = HeldGrip::Tool}},
            {"_spear", {.kind = ItemKind::Spear}},
            {"_pickaxe", tool},
            {"_axe", tool},
            {"_shovel", tool},
            {"_hoe", tool},
            {"_on_a_stick", tool},
            {"_carpet", layer},
        }};
        constexpr int dragonHead = 5;
    }

    ItemLook itemLook(const std::string& name, int aux, std::optional<bool> handEquipped) {
        std::string_view id = name;
        if (id.starts_with("minecraft:")) {
            id.remove_prefix(10);
        }
        if (const auto known = looks.find(id); known != looks.end()) {
            const bool dragon = id == "skull" && (aux < 0 || aux >= dragonHead);
            return dragon ? ItemLook{} : known->second;
        }
        ItemLook found = of(ui::IsFood(name) ? ItemKind::Food : ItemKind::Plain);
        for (const auto& [suffix, look] : families) {
            if (id.ends_with(suffix)) {
                found = look;
                found.spear = bedrock::FindSpear(name);
                break;
            }
        }
        if (handEquipped && found.kind != ItemKind::Spear) {
            found.tool = *handEquipped;
            found.grip = *handEquipped ? HeldGrip::Tool : HeldGrip::Flat;
        }
        return found;
    }
}
