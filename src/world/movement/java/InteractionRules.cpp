#include "world/movement/java/InteractionRules.hpp"

#include "world/movement/java/1.12.2/BlocksAndItems.hpp"
#include "world/movement/java/1.8.9/BlocksAndItems.hpp"
#include "world/movement/java/1.8.9/Physics.hpp"

#include <algorithm>
#include <cmath>
#include <span>
#include <utility>

namespace perlin::physics::interact {
    namespace {
        constexpr BlockRules unknownBlock{.item = false};
        constexpr ItemRules unknownItem;
        constexpr ItemRules record{.onBlock = OnBlock::Record};

        constexpr Box around(const State& state, double halfWidth, double height) {
            return {state.x - halfWidth, state.y,          state.z - halfWidth,
                    state.x + halfWidth, state.y + height, state.z + halfWidth};
        }

        constexpr void addRows(InteractionRules& rules, std::span<const BlockRow> blocks,
                               std::span<const ItemRow> items) {
            for (const auto& row : blocks) {
                rules.blocks[row.id] = row.rules;
            }
            for (const auto& row : items) {
                rules.items[row.id - InteractionRules::kFirstItem] = row.rules;
            }
        }

        constexpr InteractionRules sharedRules() {
            InteractionRules rules{
                .blocks = {},
                .items = {},
                .body =
                    [](const State& state) {
                        return around(state, 0.3, 1.8);
                    },
                .solidBlocksStopBelowTop = true,
            };
            rules.blocks.fill(unknownBlock);
            addRows(rules, java189::kBlockRows, java189::kItemRows);
            return rules;
        }

        constexpr InteractionRules rules189() {
            InteractionRules rules = sharedRules();
            rules.asksWholeBlock = true;
            for (const int id : java189::kSturdyBlocks) {
                rules.blocks[id].sturdy = rules.blocks[id].full = rules.blocks[id].opaque = true;
            }
            for (const int id : java189::kWeakCubes) {
                rules.blocks[id].full = rules.blocks[id].opaque = true;
            }
            for (const int id : java189::kSeeThroughCubes) {
                rules.blocks[id].full = true;
                rules.blocks[id].opaque = false;
            }
            return rules;
        }

        constexpr InteractionRules rules1122() {
            InteractionRules rules = sharedRules();
            rules.body = [](const State& state) {
                return around(state, 0.3, state.collisionHeight);
            };
            addRows(rules, java1122::kBlockRows, java1122::kItemRows);
            return rules;
        }

        constexpr InteractionRules rules1201() {
            InteractionRules rules = rules1122();
            rules.body = [](const State& state) {
                return around(state, java189::kHalfWidth, state.collisionHeight);
            };
            rules.solidBlocksStopBelowTop = false;
            rules.forgottenY = -64;
            return rules;
        }

        struct HeldTool {
            MiningTool tool;
            float speed;
            int level;
        };

        HeldTool heldTool(std::string_view item) {
            constexpr std::string_view prefix = "minecraft:";
            if (item.starts_with(prefix)) {
                item.remove_prefix(prefix.size());
            }
            if (item == "shears") {
                return {MiningTool::Shears, 1, 0};
            }
            struct Kind {
                std::string_view suffix;
                MiningTool tool;
            };
            static constexpr Kind kinds[]{{"_pickaxe", MiningTool::Pickaxe},
                                          {"_axe", MiningTool::Axe},
                                          {"_shovel", MiningTool::Shovel},
                                          {"_sword", MiningTool::Sword}};
            struct Material {
                std::string_view prefix;
                float speed;
                int level;
            };
            static constexpr Material materials[]{
                {"wooden_", 2, 1}, {"stone_", 4, 2}, {"iron_", 6, 3}, {"diamond_", 8, 4}, {"golden_", 12, 1}};
            for (const auto& kind : kinds) {
                for (const auto& material : materials) {
                    if (item.ends_with(kind.suffix) && item.starts_with(material.prefix)) {
                        return {kind.tool, material.speed, material.level};
                    }
                }
            }
            return {MiningTool::None, 1, 0};
        }
    }

    constinit const InteractionRules java189Rules = rules189();
    constinit const InteractionRules java1122Rules = rules1122();
    constinit const InteractionRules java1201Rules = rules1201();

    const BlockRules& InteractionRules::block(int id) const {
        return id >= 0 && id < static_cast<int>(blocks.size()) ? blocks[id] : unknownBlock;
    }

    const ItemRules& InteractionRules::item(int id) const {
        if (id >= item::FirstRecord && id <= item::LastRecord) {
            return record;
        }
        const int row = id - kFirstItem;
        return row >= 0 && row < kItems ? items[row] : unknownItem;
    }

    int InteractionRules::ItemBlock(int id) const {
        if (item(id).onBlock == OnBlock::Banner) {
            return item(id).places;
        }
        return block(id).item ? id : 0;
    }

    bool InteractionRules::Replaceable(uint16_t raw, uint16_t below) const {
        const int id = BlockId(raw), meta = BlockMeta(raw);
        if (id == block::SnowLayer) {
            return meta == 0;
        }
        if (id == block::DoublePlant) {
            constexpr int upperHalf = 8, tallGrass = 2, largeFern = 3;
            if ((meta & upperHalf) && BlockId(below) != block::DoublePlant) {
                return false;
            }
            const int variant = BlockMeta(meta & upperHalf ? below : raw) & 7;
            return variant == tallGrass || variant == largeFern;
        }
        return block(id).replaceable;
    }

    bool InteractionRules::SolidTop(uint16_t raw) const {
        constexpr int upperSlab = 8, upsideDown = 4, highSnow = 6;
        const int id = BlockId(raw);
        if (asksWholeBlock && block(id).sturdy) {
            return true;
        }
        switch (block(id).top) {
        case Top::Always:
            return !asksWholeBlock;
        case Top::Never:
            // 1.8.9 means the full block of snow, but it is one layer short.
            return asksWholeBlock &&
                   (id == block::Hopper || (id == block::SnowLayer && BlockMeta(raw) == highSnow));
        case Top::UpperSlab:
            return (BlockMeta(raw) & upperSlab) != 0;
        case Top::UpsideDownStairs:
            return (BlockMeta(raw) & upsideDown) != 0;
        }
        std::unreachable();
    }

    bool InteractionRules::NormalCube(uint16_t raw) const {
        const auto& rules = block(BlockId(raw));
        if (asksWholeBlock) {
            return rules.sturdy && BlockId(raw) != block::RedstoneBlock;
        }
        return SolidTop(raw) && rules.solid && rules.doubled == 0 && rules.box && rules.box->y1 >= 1 &&
               rules.box->x0 == 0;
    }

    bool InteractionRules::Sturdy(uint16_t raw) const {
        return asksWholeBlock ? block(BlockId(raw)).sturdy : NormalCube(raw);
    }

    bool InteractionRules::TorchStands(uint16_t below) const {
        const int ground = BlockId(below);
        return SolidTop(below) || block(ground).fence || ground == block::Glass ||
               ground == block::CobblestoneWall || ground == block::StainedGlass;
    }

    bool InteractionRules::Grows(uint16_t raw) const {
        const int meta = BlockMeta(raw);
        switch (block(BlockId(raw)).bonemeal) {
        case Bonemeal::Never:
            return false;
        case Bonemeal::Always:
            return true;
        case Bonemeal::TallGrass:
            return meta != 0;
        case Bonemeal::DoublePlant:
            return (meta & 8) == 0 && !Replaceable(raw);
        case Bonemeal::Crop:
            return meta < 7;
        case Bonemeal::Cocoa:
            return (meta >> 2) < 2;
        }
        std::unreachable();
    }

    bool InteractionRules::BlockActivates(uint16_t raw, int heldItem, int heldDamage, bool allowEdit,
                                          bool creative, bool tileEntity, bool potEmpty) const {
        switch (block(BlockId(raw)).activation) {
        case Activation::Never:
            return false;
        case Activation::Always:
            return true;
        case Activation::WithRecord:
            return (BlockMeta(raw) & 1) != 0;
        case Activation::MayBuild:
            return allowEdit;
        case Activation::CommandBlock:
            return creative && tileEntity;
        case Activation::Ignition:
            return item(heldItem).ignites;
        case Activation::Potting: {
            constexpr int fern = 2;
            const bool plant = block(heldItem).potted && (heldItem != block::TallGrass || heldDamage == fern);
            return plant && tileEntity && potEmpty;
        }
        }
        std::unreachable();
    }

    int HorizontalFacing(float yaw) {
        return static_cast<int>(std::floor(static_cast<double>(yaw * 4.0f / 360.0f) + 0.5)) & 3;
    }

    std::optional<uint16_t> InteractionRules::PlacedState(int id, int damage, int face, float hitY, float yaw,
                                                          uint16_t clicked) const {
        const int facing = HorizontalFacing(yaw);
        const bool upper = face == 0 || (face != 1 && hitY > 0.5f);
        const int axis = face < 2 ? 0 : face < 4 ? 8 : 4;
        const auto state = [id](int meta) {
            return BlockState(id, meta);
        };
        switch (block(id).placement) {
        case Placement::Plain:
            return state(0);
        case Placement::Variant:
            return state(damage);
        case Placement::Stairs: {
            static constexpr int ascending[4] = {2, 1, 3, 0};
            return state(ascending[facing] | (upper ? 4 : 0));
        }
        case Placement::Slab:
            return state((damage & 7) | (upper ? 8 : 0));
        case Placement::PurpurSlab:
            return state(upper ? 8 : 0);
        case Placement::Log:
            return state((damage & 3) | axis);
        case Placement::Axis:
            return state(axis);
        case Placement::Quartz: {
            constexpr int pillar = 2;
            return state(damage == pillar ? (face < 2 ? 2 : face < 4 ? 4 : 3) : damage);
        }
        case Placement::FacingPlayer:
            return state((facing + 2) & 3);
        case Placement::ClickedFace:
            return state(face);
        case Placement::Leaves:
            return state((damage & 3) | 4);
        case Placement::Sapling:
            return state(damage & 7);
        case Placement::Torch:
            return state(face >= 2 ? 6 - face : 5);
        case Placement::Ladder:
            return state(face >= 2 ? face : 2);
        case Placement::Button:
            return state(face >= 2 ? 6 - face : face == 1 ? 5 : 0);
        case Placement::Lever: {
            // On the floor and the ceiling it follows the way the player looks.
            const bool alongX = facing % 2 != 0;
            return state(face >= 2 ? 6 - face : face == 1 ? (alongX ? 6 : 5) : (alongX ? 0 : 7));
        }
        case Placement::Trapdoor:
            return state(face >= 2 ? (face - 2) | (hitY > 0.5f ? 8 : 0) : 0);
        case Placement::Vine: {
            // One bit for each wall it holds on to: south, west, north and east.
            static constexpr int walls[6] = {0, 0, 1, 4, 8, 2};
            return state(walls[face]);
        }
        case Placement::Gate:
            return state(facing);
        case Placement::TripwireHook: {
            static constexpr int directions[6] = {0, 0, 2, 0, 1, 3};
            return state(directions[face]);
        }
        case Placement::Hopper:
            return state(face >= 2 ? face ^ 1 : 0);
        case Placement::FacesPlayer: {
            static constexpr int behind[4] = {2, 5, 3, 4};
            return state(behind[facing]);
        }
        case Placement::PortalFrame:
            return state((facing + 2) & 3);
        case Placement::MushroomBlock: {
            constexpr int capOnEverySide = 14;
            return state(capOnEverySide);
        }
        case Placement::Anvil:
            return state(((facing + 1) & 3) | ((damage & 3) << 2));
        case Placement::EndRod:
            return state(clicked == state(face) ? face ^ 1 : face);
        case Placement::Unpredicted:
            return std::nullopt;
        }
        std::unreachable();
    }

    bool InteractionRules::StartsUsing(int id, int damage, int hunger, bool invulnerable, bool creative,
                                       bool hasArrow) const {
        constexpr int fullHunger = 20;
        switch (item(id).airUse) {
        case AirUse::Never:
            return false;
        case AirUse::Always:
            return true;
        case AirUse::NeedsArrow:
            return creative || hasArrow;
        case AirUse::Food:
            return hunger < fullHunger && !invulnerable;
        case AirUse::AlwaysEdible:
            return !invulnerable;
        case AirUse::DrinkOrThrow:
            return (damage & kSplashPotion) == 0;
        }
        std::unreachable();
    }

    bool InteractionRules::ThrowsOnClient(int id, int damage, bool creative) const {
        const auto& rules = item(id);
        const bool splash = rules.airUse == AirUse::DrinkOrThrow && (damage & kSplashPotion) != 0;
        return !creative && (rules.thrown || splash);
    }

    bool InteractionRules::AirUseSucceeds(int id, bool gliding) const {
        const auto success = item(id).airSuccess;
        return success == AirSuccess::Always || (success == AirSuccess::WhileGliding && gliding);
    }

    float InteractionRules::MiningProgress(uint16_t raw, const MiningConditions& c,
                                           MiningBlock unknown) const {
        using Tool = MiningTool;
        const auto& rules = block(BlockId(raw));
        const MiningBlock block = rules.mining.value_or(unknown);
        if (block.hardness < 0) {
            return 0;
        }
        if (block.hardness == 0) {
            return 1;
        }
        const auto held = heldTool(c.item);
        float speed = 1;
        if (held.tool == Tool::Shears) {
            speed = rules.shearsSpeed;
        } else if (held.tool == Tool::Sword) {
            speed = rules.swordSpeed;
        } else if (held.tool != Tool::None && held.tool == block.tool) {
            speed = held.speed;
        }
        const bool harvest = rules.needsBlade ? held.tool == Tool::Sword || held.tool == Tool::Shears
                                              : block.harvestLevel == 0 || (held.tool == block.tool &&
                                                                            held.level >= block.harvestLevel);
        if (speed > 1 && c.efficiency > 0) {
            const float n = static_cast<float>(std::clamp(c.efficiency, 0, 255));
            speed += n * n + 1;
        }
        if (c.haste > 0) {
            speed *= 1 + 0.2f * static_cast<float>(c.haste);
        }
        if (c.fatigue > 0) {
            constexpr float factors[] = {.3f, .09f, .0027f, .00081f};
            speed *= factors[std::min(c.fatigue, 4) - 1];
        }
        if (c.headInWater && !c.aquaAffinity) {
            speed /= 5;
        }
        if (!c.onGround) {
            speed /= 5;
        }
        return speed / block.hardness / (harvest ? 30.f : 100.f);
    }

    bool InteractSucceeds(std::string_view type, bool player, bool baby, bool sneaking, int variant, int held,
                          bool heldNamed, bool spectator) {
        using namespace item;
        if (spectator || player) {
            return false;
        }
        const auto holds = [held](std::initializer_list<int> items) {
            return std::ranges::find(items, held) != items.end();
        };
        if (type == "minecraft:villager") {
            return !sneaking && held != SpawnEgg && !baby;
        }
        if (type == "minecraft:boat" || type == "minecraft:item_frame") {
            return true;
        }
        if (type == "minecraft:minecart") {
            enum { Empty, Chest, Furnace, Hopper = 5 };
            return variant == Empty || variant == Chest || variant == Furnace || variant == Hopper;
        }
        if (type == "minecraft:horse") {
            return !baby;
        }
        static constexpr std::string_view lifeless[]{"minecraft:armor_stand", "minecraft:painting",
                                                     "minecraft:leash_knot",  "minecraft:item",
                                                     "minecraft:xp_orb",      "minecraft:arrow"};
        if (std::ranges::find(lifeless, type) != std::end(lifeless)) {
            return false;
        }
        if (held == Lead || (held == NameTag && heldNamed) || held == SpawnEgg) {
            return true;
        }
        if (type == "minecraft:cow") {
            return holds({Bucket}) ? !baby : held == Wheat;
        }
        if (type == "minecraft:mooshroom") {
            return holds({Bucket, Bowl, item::Shears}) ? !baby : held == Wheat;
        }
        if (type == "minecraft:sheep") {
            return holds({item::Shears, Dye, Wheat});
        }
        if (type == "minecraft:pig") {
            return holds({Saddle, Carrot});
        }
        if (type == "minecraft:chicken") {
            return holds({WheatSeeds, PumpkinSeeds, MelonSeeds, NetherWart});
        }
        if (type == "minecraft:rabbit") {
            return holds({static_cast<int>(block::Dandelion), Carrot, GoldenCarrot});
        }
        if (type == "minecraft:ocelot") {
            return held == Fish;
        }
        if (type == "minecraft:wolf") {
            return holds({Bone, Porkchop, CookedPorkchop, Beef, CookedBeef, item::Chicken, CookedChicken,
                          RottenFlesh});
        }
        return false;
    }
}
