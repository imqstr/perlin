#include "client/systems/multiplayer/java/ProtocolRules.hpp"

#include "network/java/1.12.2/Java1122Registry.hpp"
#include "network/java/1.12.2/Java1122SessionWire.hpp"
#include "network/java/1.20.1/Java1201.hpp"
#include "network/java/1.20.1/Java1201Play.hpp"
#include "network/java/1.8.9/ActorSizes.hpp"
#include "network/java/JavaActorTypes.hpp"
#include "network/java/JavaChat.hpp"
#include "network/java/JavaLegacyBlocks.hpp"
#include "util/java/1.20.1/Java1201Traits.hpp"

#include <bit>
#include <cmath>

namespace perlin::java {
    namespace {
        constexpr size_t kPlayerSlots1201 = 46;
        constexpr size_t kUnlimitedName = 32767 * 4;

        std::array<double, 3> FixedPosition(Reader& in) {
            std::array<double, 3> position{};
            for (double& axis : position)
                axis = static_cast<int32_t>(in.U32()) / 32.0;
            return position;
        }

        std::array<double, 3> DoublePosition(Reader& in) {
            std::array<double, 3> position{};
            if (!v1122::ReadEntityPosition(in, position))
                in.ok = false;
            return position;
        }

        double RelativeMove189(Reader& in) {
            return static_cast<int8_t>(in.U8()) / 32.0;
        }

        uint32_t FixedCount(Reader& in) {
            return in.U32();
        }

        uint32_t VarCount(Reader& in) {
            return in.Var();
        }

        double FloatCoordinate(Reader& in) {
            return in.F32();
        }

        double DoubleCoordinate(Reader& in) {
            return in.F64();
        }

        int TruncatedCell(double coordinate) {
            return static_cast<int>(coordinate);
        }

        int FlooredCell(double coordinate) {
            return static_cast<int>(std::floor(coordinate));
        }

        bool ReadLegacySlot(Reader& in, WindowSlot& out) {
            out.window = static_cast<int8_t>(in.U8());
            out.slot = static_cast<int16_t>(in.U16());
            return ReadSlot(in, out.item);
        }

        bool ReadSlot1201(Reader& in, WindowSlot& out) {
            out.window = static_cast<int8_t>(in.U8());
            out.revision = in.Var();
            out.slot = static_cast<int16_t>(in.U16());
            return v763::ReadItem(in, out.item);
        }

        bool ReadStacks(Reader& in, uint32_t count, size_t smallest, bool (*read)(Reader&, Slot&),
                        std::vector<Slot>& slots) {
            if (count > 1024 || count > in.Remaining() / smallest)
                return false;
            slots.resize(count);
            return std::ranges::all_of(slots, [&](Slot& slot) {
                return read(in, slot);
            });
        }

        bool ReadLegacyContents(Reader& in, WindowContents& out) {
            out.window = in.U8();
            return ReadStacks(in, in.U16(), 2, ReadSlot, out.slots);
        }

        bool ReadContents1201(Reader& in, WindowContents& out) {
            out.window = in.U8();
            out.revision = in.Var();
            if (!ReadStacks(in, in.Var(), 1, v763::ReadItem, out.slots) ||
                !v763::ReadItem(in, out.cursor.emplace()))
                return false;

            return out.window != 0 || out.slots.size() == kPlayerSlots1201;
        }

        std::optional<WindowSpec> Window1201(std::string_view type, int slots) {
            if (const auto* menu = WorkstationFor(type))
                return WindowSpec{menu->kind, menu->slots};
            return DescribeWindow(type, slots, true);
        }

        std::string ItemName189(const Slot& item) {
            return ItemName(item.id, item.damage);
        }

        std::string ItemName1201(const Slot& item) {
            if (Empty(item))
                return {};
            return item.id >= v763::kFirstOwnItem ? std::string(v763::ItemName(item.id - v763::kFirstOwnItem))
                                                  : ItemName189(item);
        }

        v763::ItemDetails DescribeLegacyItem(const Slot& item) {
            v763::ItemDetails details{.display = DescribeSlot(item), .damage = item.damage};
            auto& display = details.display;
            display.name = LegacyDisplayText(display.name);
            for (auto& line : display.lore)
                line = LegacyDisplayText(line);
            for (auto& stack : display.contents)
                stack.name = LegacyDisplayText(stack.name);
            details.enchanted = !display.enchants.empty();
            return details;
        }

        bool ReadLegacyMap(Reader& in, MapPatch& patch, bool& iconsChanged, bool tracking) {
            iconsChanged = true;
            return ReadMapPatch(in, patch, tracking);
        }

        std::string LegacyObjectiveTitle(Reader& in) {
            auto title = in.String(32 * 4);
            in.String(16 * 4); // Render type
            return title;
        }

        std::string ObjectiveTitle1201(Reader& in) {
            auto title = ChatText(in.String());
            in.Var(); // Render type
            return title;
        }

        constexpr std::string_view horse[] = {"minecraft:horse"};
        constexpr std::string_view horses1122[] = {"minecraft:horse", "minecraft:donkey", "minecraft:mule",
                                                   "minecraft:skeleton_horse", "minecraft:zombie_horse"};

        constexpr AttributeName attributes189[] = {{"generic.movementSpeed", Attribute::MovementSpeed},
                                                   {"generic.maxHealth", Attribute::MaxHealth}};
        constexpr AttributeName attributes1122[] = {{"generic.movementSpeed", Attribute::MovementSpeed},
                                                    {"generic.maxHealth", Attribute::MaxHealth},
                                                    {"generic.attackSpeed", Attribute::AttackSpeed}};
        constexpr AttributeName attributes1201[] = {
            {"minecraft:generic.movement_speed", Attribute::MovementSpeed},
            {"minecraft:generic.max_health", Attribute::MaxHealth},
            {"minecraft:generic.attack_speed", Attribute::AttackSpeed},
            {"minecraft:generic.knockback_resistance", Attribute::KnockbackResistance}};

        constexpr TitleAction titles189[] = {TitleAction::Title, TitleAction::Subtitle, TitleAction::Times,
                                             TitleAction::Clear, TitleAction::Reset};
        constexpr TitleAction titles1122[] = {TitleAction::Title,     TitleAction::Subtitle,
                                              TitleAction::ActionBar, TitleAction::Times,
                                              TitleAction::Clear,     TitleAction::Reset};

        const LegacyPackets packets189{
            .dimension =
                [](Reader& in) {
                    return int{static_cast<int8_t>(in.U8())};
                },
            .spawnUuidBytes = 0,
            .objectAlwaysMoves = false,
            .pickupHasCount = false,
            .mobId =
                [](Reader& in) {
                    return int{in.U8()};
                },
            .mobType =
                [](int id) {
                    return FindActorType(id, actor_types::mobs);
                },
            .objectType =
                [](int id) {
                    return FindActorType(id, actor_types::objects);
                },
            .boatBox = {1.5f, .6f},
            .mobBox = v189::SizeOf,
            .equipmentSlot =
                [](Reader& in) {
                    const int slot = static_cast<int16_t>(in.U16());
                    return slot > 0 ? slot + 1 : slot;
                },
            .effectParticleBits = 0xff,
            .readSound =
                [](Reader& in, NamedSound& sound) {
                    return ReadNamedSound(in, sound);
                },
            .readParticles =
                [](Reader& in, ParticleBurst& burst) {
                    return ReadParticleBurst(in, burst);
                },
            .teamsHaveCollision = false,
        };

        const LegacyPackets packets1122{
            .dimension =
                [](Reader& in) {
                    return std::bit_cast<int32_t>(in.U32());
                },
            .spawnUuidBytes = 16,
            .objectAlwaysMoves = true,
            .pickupHasCount = true,
            .mobId =
                [](Reader& in) {
                    return static_cast<int>(in.Var());
                },
            .mobType =
                [](int id) {
                    return FindActorType(id, actor_types::mobs, actor_types::mobsSince19);
                },
            .objectType =
                [](int id) {
                    return FindActorType(id, actor_types::objects, actor_types::objectsSince19);
                },
            .boatBox = {1.375f, .5625f},
            .equipmentSlot =
                [](Reader& in) {
                    return static_cast<int>(in.Var());
                },
            .effectParticleBits = 0x02,
            .readSound =
                [](Reader& in, NamedSound& sound) {
                    return ReadNamedSound(in, sound, true);
                },
            .readParticles =
                [](Reader& in, ParticleBurst& burst) {
                    return ReadParticleBurst(in, burst, true);
                },
            .teamsHaveCollision = true,
        };
    }

    const ProtocolRules protocol189{
        .legacy = &packets189,
        .position = FixedPosition,
        .relativeMove = RelativeMove189,
        .count = FixedCount,
        .playerSpawnHasItem = true,
        .playerSpawnHasMetadata = true,
        .attributes = attributes189,
        .attributeNameBytes = 64 * 4,
        .readSlot = ReadLegacySlot,
        .readContents = ReadLegacyContents,
        .window =
            [](std::string_view type, int slots) {
                return DescribeWindow(type, slots);
            },
        .prepareInventory = [](Inventory&) {},
        .itemName = ItemName189,
        .describeItem = DescribeLegacyItem,
        .lastBlockItem = 197,
        .bedColor = 14,
        .blockName = LegacyBlock,
        .blockProperties = LegacyProperties,
        .statesNeedNeighbours = true,
        .blastCoordinate = FloatCoordinate,
        .blastCell = TruncatedCell,
        .readMap =
            [](Reader& in, MapPatch& patch, bool& iconsChanged) {
                return ReadLegacyMap(in, patch, iconsChanged, false);
            },
        .mapPixel = MapArgb,
        .titles = titles189,
        .objectiveNameBytes = 16 * 4,
        .objectiveTitle = LegacyObjectiveTitle,
        .locale = "en_US",
        .brandChannel = "MC|Brand",
        .chatLength = 100,
        .horses = horse,
        .lastDigAction = 5,
        .finishesUseOnStatus = true,
        .reportsInventory = true,
        .respawnsBeforePosition = true,
    };

    const ProtocolRules protocol1122{
        .legacy = &packets1122,
        .position = DoublePosition,
        .relativeMove = v1122::RelativeCoordinate,
        .count = FixedCount,
        .playerSpawnHasMetadata = true,
        .attributes = attributes1122,
        .attributeNameBytes = 64 * 4,
        .readSlot = ReadLegacySlot,
        .readContents = ReadLegacyContents,
        .window =
            [](std::string_view type, int slots) {
                return DescribeWindow(type, slots, true);
            },
        .prepareInventory =
            [](Inventory& inventory) {
                inventory.hasOffhand = true;
            },
        .itemName =
            [](const Slot& item) {
                return v1122::ItemName(item.id, item.damage);
            },
        .describeItem = DescribeLegacyItem,
        .lastBlockItem = 255,
        .blockName = v1122::BlockName,
        .blockProperties = v1122::BlockProperties,
        .statesNeedNeighbours = true,
        .blastCoordinate = FloatCoordinate,
        .blastCell = TruncatedCell,
        .readMap =
            [](Reader& in, MapPatch& patch, bool& iconsChanged) {
                return ReadLegacyMap(in, patch, iconsChanged, true);
            },
        .mapPixel = MapArgb,
        .titles = titles1122,
        .objectiveNameBytes = 16 * 4,
        .objectiveTitle = LegacyObjectiveTitle,
        .locale = "en_US",
        .brandChannel = "MC|Brand",
        .chatLength = 100,
        .horses = horses1122,
        .lastDigAction = 6,
        .elytra = true,
    };

    const ProtocolRules protocol1201{
        .position = DoublePosition,
        .relativeMove = v1122::RelativeCoordinate,
        .count = VarCount,
        .animatesCriticalHits = true,
        .attributes = attributes1201,
        .attributeNameBytes = kUnlimitedName,
        .readSlot = ReadSlot1201,
        .readContents = ReadContents1201,
        .window = Window1201,
        .prepareInventory =
            [](Inventory& inventory) {
                inventory.hasOffhand = true;
                inventory.shieldId = v763::ItemStack(v763::ItemId("minecraft:shield"), 1).id;
                inventory.takeCraftingResult = v763::TakeCraftingResult;
            },
        .itemName = ItemName1201,
        .describeItem = v763::DescribeItem,
        .lastBlockItem = 197,
        .bedColor = 14,
        .blockName = LegacyBlock,
        .blockProperties = LegacyProperties,
        .blastCoordinate = DoubleCoordinate,
        .blastCell = FlooredCell,
        .readMap = v763::ReadMap,
        .mapPixel =
            [](uint8_t color, int, int) {
                return v763::MapPixel(color);
            },
        .titles = titles189,
        .objectiveNameBytes = kUnlimitedName,
        .objectiveTitle = ObjectiveTitle1201,
        .locale = "en_us",
        .brandChannel = "minecraft:brand",
        .chatLength = 256,
        .horses = horse,
        .lastDigAction = 6,
        .elytra = true,
        .answersEveryPack = true,
        .requestsStatistics = true,
        .reportsOpenBooks = true,
        .swapsOffhandInWindows = true,
    };
}
