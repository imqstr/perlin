#pragma once
#include "util/Java189BlockRules.hpp"
#include "util/java/MiningConditions.hpp"
#include "world/movement/PlayerPhysics.hpp"
#include "world/movement/java/LegacyIds.hpp"

#include <array>
#include <cstdint>
#include <optional>
#include <string_view>

// What the player's hands can do with each block and item before the server answers. Block states are
// the legacy ones (id << 4 | metadata), and faces are 0 down, 1 up, 2 north, 3 south, 4 west, 5 east.
namespace perlin::physics::interact {
    using java189::BlockId;
    using java189::MiningConditions;

    enum class MiningTool : uint8_t { None, Pickaxe, Axe, Shovel, Shears, Sword };

    struct MiningBlock {
        float hardness;
        MiningTool tool;
        int harvestLevel; // 0 = hand harvestable, 1 = wood/gold, 2 = stone, 3 = iron, 4 = diamond
    };

    // Where a block can stay.
    enum class Support : uint8_t {
        Anywhere,
        AnyBlock,
        SolidBlock,
        SolidTop,
        Soil,
        DeadBushSoil,
        Farmland,
        SoulSand,
        StillWater,
        Mushroom,
        DoublePlant,
        Cactus,
        Reeds,
        RedstoneWire,
        PressurePlate,
        SnowLayer,
        AwayFromCactus,
        Chest,
        Torch,
        Ladder,
        Button,
        TripwireHook,
        Trapdoor,
        Vine
    };

    // How the click and the item choose the metadata of the placed block.
    enum class Placement : uint8_t {
        Plain,
        Variant,
        Stairs,
        Slab,
        PurpurSlab,
        Log,
        Axis,
        Quartz,
        FacingPlayer,
        ClickedFace,
        Leaves,
        Sapling,
        Torch,
        Ladder,
        Button,
        Lever,
        Trapdoor,
        Vine,
        Gate,
        TripwireHook,
        Hopper,
        FacesPlayer,
        PortalFrame,
        MushroomBlock,
        Anvil,
        EndRod,
        Unpredicted
    };

    // When a right click on the block is consumed on the client.
    enum class Activation : uint8_t { Never, Always, WithRecord, MayBuild, CommandBlock, Ignition, Potting };

    enum class Bonemeal : uint8_t { Never, Always, TallGrass, DoublePlant, Crop, Cocoa };

    // Whether rails, plates, torches and redstone can stand on the block.
    enum class Top : uint8_t { Always, Never, UpperSlab, UpsideDownStairs };

    struct BlockRules {
        std::optional<MiningBlock> mining;
        bool item = true;
        bool replaceable = false;
        bool solid = true;
        std::optional<Box> box = Box{0, 0, 0, 1, 1, 1};
        Top top = Top::Always;
        Support support = Support::Anywhere;
        Placement placement = Placement::Plain;
        Activation activation = Activation::Never;
        Bonemeal bonemeal = Bonemeal::Never;
        int doubled = 0; // the double slab of a slab
        float shearsSpeed = 1, swordSpeed = 1;
        bool needsBlade = false; // only a sword or shears yield the drop
        bool anvilReplaces = false;
        bool rail = false, fence = false, potted = false;
        // What 1.8.9 asks the block itself, no matter the state. Later versions ask for the face.
        bool sturdy = false; // an opaque material and a full cube
        bool full = false;   // a full cube that blocks movement
        bool opaque = false; // hides what is behind it
    };

    enum class ToolClass : uint8_t { None, Sword, Digging };

    enum class OnBlock : uint8_t {
        Nothing,
        Succeeds,
        Plant,
        Seeds,
        Door,
        Banner,
        Sign,
        Skull,
        Hoe,
        Dye,
        FlintAndSteel,
        Minecart,
        ArmorStand,
        Hanging,
        Lead,
        EnderEye,
        Record
    };

    enum class AirUse : uint8_t { Never, Always, NeedsArrow, Food, AlwaysEdible, DrinkOrThrow };
    enum class AirSuccess : uint8_t { Never, Always, WhileGliding };

    struct ItemRules {
        ToolClass tool = ToolClass::None;
        OnBlock onBlock = OnBlock::Nothing;
        int places = 0;
        AirUse airUse = AirUse::Never;
        AirSuccess airSuccess = AirSuccess::Never;
        bool thrown = false;
        bool arrow = false;
        bool ignites = false;
    };

    constexpr int kSplashPotion = 16384;

    constexpr int BlockMeta(uint16_t raw) {
        return raw & 15;
    }
    constexpr uint16_t BlockState(int id, int meta = 0) {
        return static_cast<uint16_t>((id << 4) | (meta & 15));
    }

    inline constexpr int kFaceOffset[6][3] = {{0, -1, 0}, {0, 1, 0},  {0, 0, -1},
                                              {0, 0, 1},  {-1, 0, 0}, {1, 0, 0}};

    // 0 south, 1 west, 2 north, 3 east.
    int HorizontalFacing(float yaw);

    // Whether the click on an entity succeeds on the client.
    bool InteractSucceeds(std::string_view type, bool player, bool baby, bool sneaking, int variant,
                          int heldItem, bool heldNamed, bool spectator);

    struct InteractionRules {
        static constexpr int kFirstItem = 256, kItems = 193;

        std::array<BlockRules, 256> blocks;
        std::array<ItemRules, kItems> items;
        Box (*body)(const State& state);
        bool solidBlocksStopBelowTop = false;
        bool asksWholeBlock = false; // see BlockRules::sturdy
        int forgottenY = -1;         // the height of the block being mined once it is gone

        const BlockRules& block(int id) const;
        const ItemRules& item(int id) const;
        // The block that an item places like a block, or zero.
        int ItemBlock(int item) const;

        bool Replaceable(uint16_t raw, uint16_t below = 0) const;
        bool SolidTop(uint16_t raw) const;
        // A full cube that blocks movement.
        bool NormalCube(uint16_t raw) const;
        // Whether a torch holds on to the side of the block.
        bool Sturdy(uint16_t raw) const;
        bool TorchStands(uint16_t below) const;
        bool Grows(uint16_t raw) const;
        bool BlockActivates(uint16_t raw, int heldItem, int heldDamage, bool allowEdit, bool creative,
                            bool tileEntity = true, bool potEmpty = true) const;
        // Nothing when the server has to choose the state.
        std::optional<uint16_t> PlacedState(int item, int damage, int face, float hitY, float yaw,
                                            uint16_t clicked = 0) const;
        // A torch or ladder without support on the clicked side turns to another one.
        template <class Get>
        std::optional<uint16_t> PlacedAt(int x, int y, int z, int item, int damage, int face, float hitY,
                                         float yaw, uint16_t clicked, Get get) const;
        template <class Get>
        bool CanPlaceAt(int id, int x, int y, int z, int face, Get get, int light = 0) const;

        bool StartsUsing(int item, int damage, int hunger, bool invulnerable, bool creative,
                         bool hasArrow) const;
        bool ThrowsOnClient(int item, int damage, bool creative) const;
        bool AirUseSucceeds(int item, bool gliding) const;

        // How much of the block one tick of mining removes. `unknown` serves blocks without a row.
        float MiningProgress(uint16_t raw, const MiningConditions& conditions, MiningBlock unknown) const;
    };

    template <class Get>
    std::optional<uint16_t> InteractionRules::PlacedAt(int x, int y, int z, int id, int damage, int face,
                                                       float hitY, float yaw, uint16_t clicked,
                                                       Get get) const {
        const auto state = PlacedState(id, damage, face, hitY, yaw, clicked);
        const auto placement = block(id).placement;
        if (placement != Placement::Torch && placement != Placement::Ladder)
            return state;
        if (placement == Placement::Torch && face == 1 && TorchStands(get(x, y - 1, z)))
            return state;
        const auto holds = [&](int side) {
            const auto& off = kFaceOffset[side ^ 1];
            const uint16_t behind = get(x + off[0], y + off[1], z + off[2]);
            return placement == Placement::Torch ? Sturdy(behind) : NormalCube(behind);
        };
        if (face >= 2 && holds(face))
            return state;
        for (const int side : {2, 5, 3, 4})
            if (holds(side))
                return PlacedState(id, damage, side, hitY, yaw, clicked);
        return PlacedState(id, damage, 1, hitY, yaw, clicked);
    }

    template <class Get>
    bool InteractionRules::CanPlaceAt(int id, int x, int y, int z, int face, Get get, int light) const {
        const uint16_t below = get(x, y - 1, z);
        const int ground = BlockId(below);
        const auto at = [&](int f) {
            return get(x + kFaceOffset[f][0], y + kFaceOffset[f][1], z + kFaceOffset[f][2]);
        };
        const auto beside = [&](const auto& holds) {
            for (int f = 2; f < 6; ++f)
                if (holds(at(f)))
                    return true;
            return false;
        };
        const auto opaque = [&](uint16_t raw) {
            return asksWholeBlock ? block(BlockId(raw)).opaque : NormalCube(raw);
        };
        const auto soil = [&] {
            return ground == block::Grass || ground == block::Dirt || ground == block::Farmland;
        };
        switch (block(id).support) {
        case Support::Anywhere:
            return true;
        case Support::AnyBlock:
            return ground != block::Air;
        case Support::SolidBlock:
            return block(ground).solid;
        case Support::SolidTop:
            return SolidTop(below);
        case Support::Soil:
            return soil();
        case Support::DeadBushSoil:
            return ground == block::Sand || ground == block::HardenedClay || ground == block::StainedClay ||
                   ground == block::Dirt;
        case Support::Farmland:
            return ground == block::Farmland;
        case Support::SoulSand:
            return ground == block::SoulSand;
        case Support::StillWater:
            return ground == block::Water;
        case Support::Mushroom: {
            constexpr int podzol = 2;
            if (ground == block::Mycelium || (ground == block::Dirt && BlockMeta(below) == podzol))
                return true;
            return light < 13 && opaque(below);
        }
        case Support::DoublePlant:
            return soil() && get(x, y + 1, z) == 0;
        case Support::Cactus:
            for (int f = 2; f < 6; ++f)
                if (block(BlockId(at(f))).solid)
                    return false;
            return ground == block::Cactus || ground == block::Sand;
        case Support::Reeds:
            if (ground == block::Reeds)
                return true;
            if (ground != block::Grass && ground != block::Dirt && ground != block::Sand)
                return false;
            for (int f = 2; f < 6; ++f) {
                const int bank = BlockId(get(x + kFaceOffset[f][0], y - 1, z + kFaceOffset[f][2]));
                if (bank == block::Water || bank == block::FlowingWater)
                    return true;
            }
            return false;
        case Support::RedstoneWire:
            return SolidTop(below) || ground == block::Glowstone;
        case Support::PressurePlate:
            return SolidTop(below) || block(ground).fence;
        case Support::SnowLayer:
            if (ground == block::Ice || ground == block::PackedIce)
                return false;
            if (ground == block::Leaves || ground == block::AcaciaLeaves)
                return true;
            if (ground == block::SnowLayer && BlockMeta(below) >= 6)
                return true;
            return opaque(below);
        case Support::AwayFromCactus:
            for (int f = 2; f < 6; ++f)
                if (BlockId(at(f)) == block::Cactus)
                    return false;
            return true;
        case Support::Chest: {
            int chests = 0;
            for (int f = 2; f < 6; ++f) {
                if (BlockId(at(f)) != id)
                    continue;
                const int nx = x + kFaceOffset[f][0], nz = z + kFaceOffset[f][2];
                for (int g = 2; g < 6; ++g)
                    if (BlockId(get(nx + kFaceOffset[g][0], y, nz + kFaceOffset[g][2])) == id)
                        return false;
                ++chests;
            }
            return chests <= 1;
        }
        case Support::Torch:
            return TorchStands(below) || beside([&](uint16_t raw) {
                       return Sturdy(raw);
                   });
        case Support::Ladder:
            return beside([&](uint16_t raw) {
                return NormalCube(raw);
            });
        case Support::Button:
            return face == 1 ? SolidTop(below) : NormalCube(at(face ^ 1));
        case Support::TripwireHook:
            return face >= 2 && NormalCube(at(face ^ 1));
        case Support::Trapdoor: {
            if (face < 2)
                return false;
            const uint16_t behind = at(face ^ 1);
            const auto& holder = block(BlockId(behind));
            if (asksWholeBlock)
                return holder.sturdy || BlockId(behind) == block::Glowstone || holder.doubled != 0 ||
                       holder.placement == Placement::Stairs;
            return NormalCube(behind) || BlockId(behind) == block::Glowstone || holder.doubled != 0 ||
                   (SolidTop(behind) && holder.box && holder.box->y1 >= 1);
        }
        case Support::Vine: {
            const auto full = [&](uint16_t n) {
                if (asksWholeBlock)
                    return block(BlockId(n)).full;
                return NormalCube(n) && BlockId(n) != block::Chest && BlockId(n) != block::TrappedChest;
            };
            if (face == 1)
                return full(get(x, y + 1, z));
            return face >= 2 && full(at(face ^ 1));
        }
        }
        return true;
    }

    constexpr MiningBlock kUnbreakable{-1, MiningTool::None, 0};
    constexpr MiningBlock kInstant{0, MiningTool::None, 0};
    constexpr MiningBlock ByHand(float hardness) {
        return {hardness, MiningTool::None, 0};
    }
    constexpr MiningBlock Pickaxe(float hardness, int level = 0) {
        return {hardness, MiningTool::Pickaxe, level};
    }
    constexpr MiningBlock Axe(float hardness) {
        return {hardness, MiningTool::Axe, 0};
    }
    constexpr MiningBlock Shovel(float hardness, int level = 0) {
        return {hardness, MiningTool::Shovel, level};
    }
    constexpr MiningBlock Shears(float hardness) {
        return {hardness, MiningTool::Shears, 0};
    }
    constexpr MiningBlock Sword(float hardness) {
        return {hardness, MiningTool::Sword, 0};
    }

    constexpr Box Layer(double height) {
        return {0, 0, 0, 1, height, 1};
    }
    constexpr Box Post(double inset, double height) {
        return {inset, 0, inset, 1 - inset, height, 1 - inset};
    }

    struct BlockRow {
        int id;
        BlockRules rules;
    };
    struct ItemRow {
        int id;
        ItemRules rules;
    };

    extern const InteractionRules java189Rules;
    extern const InteractionRules java1122Rules;
    extern const InteractionRules java1201Rules;
}
