#include "server/blocks/BlockRules.hpp"

#include "world/actor/ActorManager.hpp"
#include "world/container/ContainerKind.hpp"
#include "world/level/block/Blocks.hpp"
#include "world/level/block/Waterlog.hpp"
#include "world/level/levelgen/bedrock/BlockTraits.hpp"

#include <algorithm>
#include <span>
#include <string_view>
#include <tuple>
#include <utility>

namespace perlin::server {
    namespace {
        using Joint = BlockRules::Joint;
        using Growth = BlockRules::Growth;
        using Footing = BlockRules::Footing;

        bool OneOf(std::string_view name, std::initializer_list<std::string_view> names) {
            return std::ranges::find(names, name) != names.end();
        }
        bool HasAny(std::string_view name, std::span<const std::string_view> parts) {
            return std::ranges::any_of(parts, [&](std::string_view part) {
                return name.contains(part);
            });
        }

        Joint JointOf(uint16_t id, std::string_view n) {
            if (n == "iron_bars" || n.ends_with("glass_pane"))
                return Joint::Pane;
            if (n == "nether_brick_fence")
                return Joint::NetherFence;
            if (n.ends_with("_fence"))
                return Joint::WoodFence;
            if (n == "fence_gate" || n.ends_with("_fence_gate"))
                return Joint::Gate;
            if (n.ends_with("_wall") && !n.contains("_sign") && !n.contains("_banner") &&
                !n.contains("torch") && !n.contains("_head") && !n.contains("_skull") && !n.contains("_fan"))
                return Joint::Wall;
            if (n.contains("torch") ||
                OneOf(n, {"lantern", "soul_lantern", "standing_sign", "standing_banner"}) ||
                n.ends_with("_standing_sign") || n.contains("pressure_plate"))
                return Joint::WallTop;
            if (n.contains("leaves") || n.contains("shulker_box") ||
                OneOf(n, {"pumpkin", "carved_pumpkin", "lit_pumpkin", "melon_block", "barrier"}))
                return Joint::Refused;
            if (!BlockSolid(id))
                return Joint::None;
            static constexpr std::string_view kPartial[] = {"slab",
                                                            "stairs",
                                                            "door",
                                                            "trapdoor",
                                                            "chest",
                                                            "bed",
                                                            "cake",
                                                            "carpet",
                                                            "ladder",
                                                            "lantern",
                                                            "chain",
                                                            "candle",
                                                            "flower_pot",
                                                            "skull",
                                                            "head",
                                                            "button",
                                                            "anvil",
                                                            "cactus",
                                                            "hopper",
                                                            "cauldron",
                                                            "bell",
                                                            "campfire",
                                                            "farmland",
                                                            "grass_path",
                                                            "dirt_path",
                                                            "snow_layer",
                                                            "enchanting_table",
                                                            "brewing_stand",
                                                            "end_portal_frame",
                                                            "daylight_detector",
                                                            "repeater",
                                                            "comparator",
                                                            "lectern",
                                                            "stonecutter",
                                                            "grindstone",
                                                            "scaffolding",
                                                            "composter",
                                                            "conduit",
                                                            "dragon_egg",
                                                            "piston",
                                                            "sea_pickle",
                                                            "turtle_egg",
                                                            "sniffer_egg",
                                                            "frog_spawn",
                                                            "amethyst_bud",
                                                            "amethyst_cluster",
                                                            "pointed_dripstone",
                                                            "lightning_rod",
                                                            "decorated_pot",
                                                            "heavy_core",
                                                            "end_rod",
                                                            "chorus",
                                                            "bamboo",
                                                            "azalea",
                                                            "honey_block",
                                                            "soul_sand",
                                                            "mud",
                                                            "sign",
                                                            "banner",
                                                            "rail",
                                                            "bars",
                                                            "pane",
                                                            "fence",
                                                            "wall",
                                                            "hanging",
                                                            "pot",
                                                            "vault",
                                                            "trial_spawner",
                                                            "copper_golem_statue",
                                                            "shelf"};
            for (std::string_view part : kPartial)
                if (n.contains(part) && !(part == "mud" && (n.contains("brick") || n == "packed_mud")) &&
                    !(part == "bamboo" &&
                      (n.contains("block") || n.contains("planks") || n.contains("mosaic"))))
                    return Joint::None;
            return Joint::Sturdy;
        }

        Growth GrowthOf(std::string_view n) {
            if (OneOf(n, {"wheat", "carrots", "potatoes", "beetroot", "torchflower_crop"}))
                return Growth::Crop;
            if (OneOf(n, {"pumpkin_stem", "melon_stem"}))
                return Growth::Stem;
            if (n.ends_with("_sapling") && n != "bamboo_sapling")
                return Growth::Sapling;
            if (n.ends_with("leaves"))
                return Growth::Leaves;
            static constexpr std::pair<std::string_view, Growth> kByName[] = {
                {"farmland", Growth::Farmland},
                {"grass_block", Growth::Grass},
                {"mycelium", Growth::Mycelium},
                {"reeds", Growth::Reeds},
                {"cactus", Growth::Cactus},
                {"sweet_berry_bush", Growth::Berry},
                {"nether_wart", Growth::Wart},
                {"cocoa", Growth::Cocoa},
                {"budding_amethyst", Growth::Budding},
                {"kelp", Growth::Kelp}};
            for (const auto& [name, growth] : kByName)
                if (n == name)
                    return growth;
            if (n.contains("copper") && !n.starts_with("waxed_") && !n.starts_with("oxidized_") &&
                !n.contains("raw_") && !n.contains("_ore") && n != "copper_torch" && !n.contains("golem"))
                return Growth::Copper;
            return Growth::None;
        }

        Footing FootingOf(uint16_t id, std::string_view n) {
            const auto& blocks = bedrock::Blocks::Get();
            if (OneOf(n, {"vine", "glow_lichen", "sculk_vein", "cocoa"}))
                return Footing::Clinging;
            if (blocks.Text(id, "torch_facing_direction"))
                return Footing::Torch;
            if (blocks.Int(id, "facing_direction")) {
                if (n == "ladder" || n.ends_with("wall_sign") || n.ends_with("wall_banner"))
                    return Footing::Hanging;
                if (n.ends_with("button"))
                    return Footing::Button;
            }
            if (OneOf(n, {"wheat", "carrots", "potatoes", "beetroot", "melon_stem", "pumpkin_stem",
                          "torchflower_crop", "pitcher_crop"}))
                return Footing::Farmland;
            if (n.ends_with("carpet") && n != "moss_carpet" && n != "pale_moss_carpet")
                return Footing::Carpet;
            if (n.ends_with("rail"))
                return Footing::Rail;
            if (n == "nether_wart")
                return Footing::Wart;
            if (n.ends_with("pressure_plate") || n.ends_with("repeater") || n.ends_with("comparator") ||
                n.ends_with("candle") || n.ends_with("standing_sign") || n.ends_with("_sapling") ||
                OneOf(n, {"redstone_wire", "flower_pot", "standing_banner", "frame", "sapling",
                          "sweet_berry_bush"}) ||
                (n.ends_with("_door") && blocks.Entry(id).upper == 0))
                return Footing::Floor;
            if (OneOf(n, {"lantern", "soul_lantern", "copper_lantern"}))
                return Footing::Lantern;
            return Footing::Anywhere;
        }

        std::pair<int8_t, int8_t> FlammabilityOf(std::string_view n) {
            if (n.contains("crimson") || n.contains("warped"))
                return {};
            if (n == "tnt")
                return {15, 100};
            static constexpr std::string_view kWoods[] = {"oak",    "spruce",   "birch",  "jungle",
                                                          "acacia", "mangrove", "cherry", "bamboo"};
            const bool wood = HasAny(n, kWoods);
            if (n.ends_with("_planks") || (wood && (n.ends_with("_slab") || n.ends_with("_stairs"))) ||
                ((n.ends_with("_fence") || n.ends_with("_fence_gate")) && !n.contains("nether")))
                return {5, 20};
            if (n.ends_with("_log") || n.ends_with("_wood") || n == "bamboo_block" ||
                n.starts_with("stripped_"))
                return {5, 5};
            if (n.ends_with("_leaves") || n.ends_with("_wool") ||
                OneOf(n, {"dried_kelp_block", "azalea", "flowering_azalea"}))
                return {30, 60};
            if (OneOf(n, {"bookshelf", "chiseled_bookshelf", "lectern"}))
                return {30, 20};
            if (n.ends_with("_carpet") || n == "hay_block" || n == "target")
                return {60, 20};
            if (n.contains("tulip") ||
                OneOf(n, {"short_grass", "tall_grass", "fern", "large_fern", "deadbush", "vine",
                          "glow_lichen", "poppy", "dandelion", "sweet_berry_bush", "leaf_litter",
                          "pink_petals", "wildflowers", "bush", "firefly_bush"}))
                return {60, 100};
            if (OneOf(n, {"coal_block", "scaffolding", "beehive", "bee_nest", "composter"}))
                return {5, 5};
            return {};
        }

        bool WashedAway(uint16_t id, std::string_view n) {
            static constexpr std::string_view kStops[] = {
                "portal",      "door",        "sign",           "ladder",  "banner",
                "lever",       "button",      "pressure_plate", "bed",     "cake",
                "scaffolding", "end_gateway", "structure_void", "barrier", "web"};
            return !BlockSolid(id) && !BlockLiquid(id) && !waterlog::Holds(id) && !HasAny(n, kStops);
        }

        bool GivesWay(uint16_t id, std::string_view n) {
            if (n == "snow_layer")
                return bedrock::Blocks::Get().Int(id, "height").value_or(1) == 0;
            return n.starts_with("light_block") ||
                   OneOf(n, {"water",          "flowing_water",  "lava",          "flowing_lava",
                             "short_grass",    "fern",           "deadbush",      "dead_bush",
                             "seagrass",       "fire",           "soul_fire",     "vine",
                             "glow_lichen",    "structure_void", "crimson_roots", "warped_roots",
                             "nether_sprouts", "bubble_column",  "tall_grass",    "large_fern",
                             "hanging_roots",  "leaf_litter"});
        }

        bool LetsLightThrough(std::string_view n) {
            static constexpr std::string_view kParts[] = {
                "glass",      "leaves", "flower",   "sapling", "torch",      "short_grass",
                "tall_grass", "fern",   "_slab",    "_stairs", "fence",      "_wall",
                "sign",       "button", "rail",     "carpet",  "snow_layer", "pressure_plate",
                "lantern",    "vine",   "mushroom", "rose",    "tulip",      "dandelion",
                "poppy",      "orchid", "allium",   "bluet",   "daisy",      "lily",
                "bush",       "reeds",  "ladder",   "door",    "chain",      "bars"};
            return HasAny(n, kParts);
        }

        uint32_t TraitsOf(uint16_t id, std::string_view n) {
            using R = BlockRules;
            uint32_t traits = 0;
            const auto set = [&](R::Trait trait, bool on) {
                if (on)
                    traits |= trait;
            };
            set(R::Washable, WashedAway(id, n));
            set(R::Replaceable, GivesWay(id, n));
            set(R::Fire, n == "fire");
            set(R::SoulFire, n == "soul_fire");
            set(R::Soul, OneOf(n, {"soul_sand", "soul_soil"}));
            set(R::BurnsForever, OneOf(n, {"netherrack", "magma", "soul_sand", "soul_soil"}));
            set(R::Dirt, n == "dirt");
            set(R::StemGround,
                OneOf(n, {"dirt", "grass_block", "farmland", "podzol", "coarse_dirt", "moss_block"}));
            set(R::TreeGround, n.contains("dirt") || OneOf(n, {"grass_block", "podzol", "moss_block", "mud",
                                                               "farmland", "mycelium"}));
            set(R::TreeRoom, n.ends_with("leaves") || n.ends_with("_sapling") || n.contains("short_grass") ||
                                 n.contains("fern"));
            set(R::Log, n.ends_with("_log") || n.ends_with("_wood") || n == "mangrove_roots" ||
                            (n.ends_with("_stem") && !n.contains("pumpkin") && !n.contains("melon")));
            set(R::LightPasses, LetsLightThrough(n));
            set(R::Tnt, n == "tnt");
            set(R::Bedrock, n == "bedrock");
            set(R::TurnsToDirt, OneOf(n, {"grass_block", "farmland", "mycelium"}));
            return traits;
        }
    }

    BlockRules BlockRuleTable::Resolve(uint16_t id) {
        BlockRules r;
        r.known = true;
        if (id == BlockRegistry::kAir) {
            r.traits = BlockRules::Washable | BlockRules::Replaceable | BlockRules::LightPasses |
                       BlockRules::TreeRoom;
            return r;
        }
        const std::string full = BlockRegistry::Instance().Name(id);
        std::string_view n = full;
        if (n.starts_with("minecraft:"))
            n.remove_prefix(10);
        if (n == "water" || n == "flowing_water")
            r.fluid = BlockRules::Fluid::Water;
        else if (n == "lava" || n == "flowing_lava")
            r.fluid = BlockRules::Fluid::Lava;
        if (r.fluid != BlockRules::Fluid::None)
            r.fluidDepth = static_cast<int8_t>(bedrock::Blocks::Get().Int(id, "liquid_depth").value_or(0));
        r.joint = JointOf(id, n);
        r.growth = GrowthOf(n);
        r.footing = FootingOf(id, n);
        std::tie(r.fireSpread, r.burnChance) = FlammabilityOf(n);
        r.container = static_cast<int8_t>(container::KindOf(full));
        r.traits = TraitsOf(id, n);
        return r;
    }
}
