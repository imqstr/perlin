#include "client/systems/blocks/BlockUse.hpp"

#include "util/Strings.hpp"
#include "world/level/block/BlockDefinition.hpp"
#include "world/level/block/Blocks.hpp"

#include <algorithm>
#include <initializer_list>

namespace perlin::blockuse {
    bool IsReplaceable(std::string_view name) {
        return name.empty() || blocks::find(name).replaceable;
    }

    bool IsReplaceableCell(bool loaded, uint16_t id, const std::string& name) {
        return loaded && (id == 0 || (!name.empty() && IsReplaceable(name)));
    }

    bool IsUpperSlabPlacement(int face, float clickY) {
        return face == 0 || (face >= 2 && face <= 5 && clickY > 0.5f);
    }

    bool IsUpsideDownStairPlacement(int face, float clickY, bool current) {
        if (face == 0)
            return true;

        if (face == 1 || clickY <= 0.5f)
            return current;
        return true;
    }

    int StairDirection(float yaw) {

        const float turns = yaw * 4.0f / 360.0f + 0.5f;
        const int truncated = static_cast<int>(turns);
        const int quarter = (truncated - (static_cast<float>(truncated) > turns ? 1 : 0)) & 3;
        // Bedrock stores the direction of the full-height side.
        // At yaw zero the player faces south, which is state 2.
        static constexpr int kDirection[4] = {2, 1, 3, 0};
        return kDirection[quarter];
    }

    int PillarAxis(int face) {

        static constexpr int kAxis[4] = {2, 2, 1, 1};
        return face >= 2 && face <= 5 ? kAxis[face - 2] : 0;
    }

    bool IsInteractive(std::string_view name) {
        return blocks::find(name).interactive;
    }

    bool TakesUse(const std::string& blockName, int anchorCharge, const std::string& heldName) {
        if (blockName == "minecraft:respawn_anchor")
            return anchorCharge > 0 || heldName == "minecraft:glowstone";
        return IsInteractive(blockName);
    }

    namespace {
        // What goes into a composter by hand and is a block as well.
        bool Composts(std::string_view item) {
            const std::string_view name = str::StripNamespace(item);
            static constexpr std::string_view kFamilies[] = {"leaves", "sapling", "tulip", "azalea",
                                                             "eyeblossom"};
            static constexpr std::string_view kNames[] = {"allium",
                                                          "azure_bluet",
                                                          "beetroot_seeds",
                                                          "big_dripleaf",
                                                          "blue_orchid",
                                                          "brown_mushroom",
                                                          "brown_mushroom_block",
                                                          "bush",
                                                          "cactus",
                                                          "cactus_flower",
                                                          "cake",
                                                          "carrot",
                                                          "carved_pumpkin",
                                                          "cocoa_beans",
                                                          "cornflower",
                                                          "crimson_fungus",
                                                          "crimson_roots",
                                                          "dandelion",
                                                          "dried_kelp_block",
                                                          "fern",
                                                          "firefly_bush",
                                                          "glow_berries",
                                                          "glow_lichen",
                                                          "grass_block",
                                                          "hanging_roots",
                                                          "hay_block",
                                                          "kelp",
                                                          "large_fern",
                                                          "leaf_litter",
                                                          "lilac",
                                                          "lily_of_the_valley",
                                                          "mangrove_propagule",
                                                          "mangrove_roots",
                                                          "melon_block",
                                                          "melon_seeds",
                                                          "moss_block",
                                                          "moss_carpet",
                                                          "mushroom_stem",
                                                          "nether_sprouts",
                                                          "nether_wart",
                                                          "nether_wart_block",
                                                          "oxeye_daisy",
                                                          "pale_hanging_moss",
                                                          "pale_moss_block",
                                                          "pale_moss_carpet",
                                                          "peony",
                                                          "pink_petals",
                                                          "pitcher_plant",
                                                          "pitcher_pod",
                                                          "poppy",
                                                          "potato",
                                                          "pumpkin",
                                                          "pumpkin_seeds",
                                                          "red_mushroom",
                                                          "red_mushroom_block",
                                                          "red_shrub",
                                                          "rose_bush",
                                                          "sea_pickle",
                                                          "seagrass",
                                                          "shelf_mushroom",
                                                          "short_dry_grass",
                                                          "short_grass",
                                                          "shroomlight",
                                                          "small_dripleaf_block",
                                                          "spore_blossom",
                                                          "sugar_cane",
                                                          "sunflower",
                                                          "sweet_berries",
                                                          "tall_dry_grass",
                                                          "tall_grass",
                                                          "torchflower",
                                                          "torchflower_seeds",
                                                          "twisting_vines",
                                                          "vine",
                                                          "warped_fungus",
                                                          "warped_roots",
                                                          "warped_wart_block",
                                                          "waterlily",
                                                          "weeping_vines",
                                                          "wheat_seeds",
                                                          "wildflowers",
                                                          "wither_rose"};
            return std::ranges::binary_search(kNames, name) ||
                   std::ranges::any_of(kFamilies, [&](auto family) {
                       return name.contains(family);
                   });
        }

        // Which side is clicked does not matter to the server, only where the player looks.
        bool RingsFrom(const BlockRegistry& registry, uint16_t bell, float yaw) {
            const std::string attachment = registry.StateString(bell, "attachment", "standing");
            if (attachment == "hanging")
                return true;
            const bool looksAlongZ = StairDirection(yaw) >= 2;
            const bool facesAlongZ = registry.StateInt(bell, "direction", 0) % 2 == 0;
            return (looksAlongZ == facesAlongZ) == (attachment == "standing");
        }
    }

    bool TakesUse(const BlockRegistry& registry, uint16_t block, const std::string& heldName, bool holdsBlock,
                  float yaw) {
        const std::string& fullName = registry.Name(block);
        const std::string_view name = str::StripNamespace(fullName);
        const auto among = [&](std::initializer_list<std::string_view> names) {
            return std::ranges::contains(names, name);
        };
        if (name.ends_with("_sign") || name.ends_with("candle_cake") || name.ends_with("command_block") ||
            name.ends_with("_with_berries") ||
            among({"chalkboard", "dragon_egg", "jigsaw", "structure_block"}))
            return true;
        if (name == "sweet_berry_bush")
            return registry.StateInt(block, "growth", 0) >= 2;
        if (among({"decorated_pot", "frame", "glow_frame"}))
            return !heldName.empty();
        if (holdsBlock) {
            if (among({"cauldron", "flower_pot", "disc_press"}))
                return true;
            if (name == "composter")
                return registry.StateInt(block, "composter_fill_level", 0) >= 8 || Composts(heldName);
            if (name == "bell")
                return RingsFrom(registry, block, yaw);
            if (among({"jukebox", "lectern"}))
                return false;
        }
        return TakesUse(fullName, registry.StateInt(block, "respawn_anchor_charge", 0), heldName);
    }

    Result Classify(const std::string& clickedName, bool clickedTakesUse, const std::string& neighbourName,
                    int clicked[3], int face, bool holdsItem, bool holdsBlock, bool sneaking, bool brushing) {
        static const int kOff[6][3] = {{0, -1, 0}, {0, 1, 0}, {0, 0, -1}, {0, 0, 1}, {-1, 0, 0}, {1, 0, 0}};
        const int f = std::clamp(face, 0, 5);
        Result r;
        const bool clickedReplaceable = IsReplaceable(clickedName);
        for (int i = 0; i < 3; i++)
            r.dest[i] = clickedReplaceable ? clicked[i] : clicked[i] + kOff[f][i];
        if (clickedTakesUse && !(sneaking && holdsItem)) {
            r.use = Use::Interact;
            return r;
        }
        if (brushing && holdsItem && !clickedName.empty() && str::StripNamespace(clickedName) != "air") {
            std::copy_n(clicked, 3, r.dest);
            r.use = Use::Brush;
            return r;
        }
        if (holdsBlock && (clickedReplaceable || IsReplaceable(neighbourName)))
            r.use = Use::Place;
        return r;
    }
}
