#pragma once
#include "network/java/1.12.2/Java1122SessionWire.hpp"
#include "network/java/1.20.1/Java1201.hpp"
#include "network/java/JavaEntityMetadata.hpp"

#include <optional>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

namespace perlin::java {
    enum class ActorFieldKind {
        Flags,
        Air,
        Name,
        NameShown,
        Health,
        ActiveHand,
        SkinParts,
        Pose,
        Baby,
        ArmorStand,
        Wool,
        SlimeSize,
        ElderGuardian,
        WitherSkeleton,
        Item,
        FramedItem,
        FrameRotation,
        RocketTarget,
        BoatType,
        LeftPaddle,
        RightPaddle,
        NoGravity,
        CommandText,
        CommandOutput
    };

    enum ActorFlag : uint32_t {
        OnFire = 1u << 0,
        Sneaking = 1u << 1,
        Riding = 1u << 2,
        Sprinting = 1u << 3,
        UsingItem = 1u << 4,
        Invisible = 1u << 5,
        Swimming = 1u << 6,
        Gliding = 1u << 7
    };

    struct ActorField {
        ActorFieldKind kind;
        int32_t integer = 0;
        // Flags only: the flags that this version sends, set or not.
        uint32_t sent = 0;
        float real = 0;
        std::string text;
        Slot item;
    };

    // Width and height of a player in each pose of 1.20.1.
    constexpr std::pair<float, float> PoseBox(int32_t pose) {
        switch (pose) {
        case 1: // Fall flying
        case 3: // Swimming
        case 4: // Spin attack
            return {0.6f, 0.6f};
        case 2: // Sleeping
        case 7: // Dying
            return {0.2f, 0.2f};
        case 5: // Crouching
            return {0.6f, 1.5f};
        default:
            return {0.6f, 1.8f};
        }
    }

    struct MetadataTarget {
        std::string_view type;
        bool player = false;
        bool living = false;
    };

    struct MetadataRow {
        uint8_t index;
        uint8_t type;
        ActorFieldKind kind;
        bool (*applies)(const MetadataTarget&) = nullptr;
        std::optional<int32_t> (*convert)(int32_t) = nullptr;
    };

    struct MetadataFlagBit {
        uint8_t bit;
        ActorFlag flag;
    };

    struct MetadataTable {
        std::span<const MetadataRow> rows;
        std::span<const MetadataFlagBit> flags;
    };

    namespace metadata {
        using Kind = ActorFieldKind;
        using Target = MetadataTarget;

        constexpr bool OneOf(std::string_view type, std::span<const std::string_view> names) {
            return std::ranges::find(names, type) != names.end();
        }
        constexpr bool Player(const Target& target) {
            return target.player;
        }
        constexpr bool Living(const Target& target) {
            return target.living;
        }
        constexpr bool ArmorStand(const Target& target) {
            return target.type == "minecraft:armor_stand";
        }
        constexpr bool Sheep(const Target& target) {
            return target.type == "minecraft:sheep";
        }
        constexpr bool Slime(const Target& target) {
            return target.type == "minecraft:slime" || target.type == "minecraft:magma_cube";
        }
        constexpr bool Skeleton(const Target& target) {
            return target.type == "minecraft:skeleton";
        }
        constexpr bool Guardian(const Target& target) {
            return target.type == "minecraft:guardian";
        }
        constexpr std::optional<int32_t> ElderBit(int32_t value) {
            constexpr int32_t elder = 4;
            return (value & elder) != 0;
        }
        constexpr bool Item(const Target& target) {
            return target.type == "minecraft:item";
        }
        constexpr bool ItemFrame(const Target& target) {
            return target.type == "minecraft:item_frame" || target.type == "minecraft:glow_item_frame";
        }
        constexpr bool Boat(const Target& target) {
            return target.type == "minecraft:boat" || target.type == "minecraft:chest_boat";
        }
        constexpr bool Minecart(const Target& target) {
            return target.type == "minecraft:minecart";
        }
        constexpr bool Rocket(const Target& target) {
            return target.type == "minecraft:fireworks_rocket" || target.type == "minecraft:firework_rocket";
        }
        constexpr bool Animal189(const Target& target) {
            constexpr std::string_view names[] = {
                "minecraft:pig",      "minecraft:sheep", "minecraft:cow",    "minecraft:chicken",
                "minecraft:villager", "minecraft:horse", "minecraft:rabbit", "minecraft:mooshroom",
                "minecraft:ocelot",   "minecraft:wolf"};
            return OneOf(target.type, names);
        }
        constexpr bool Zombie189(const Target& target) {
            return target.type == "minecraft:zombie" || target.type == "minecraft:zombie_pigman";
        }
        constexpr bool Ageable1122(const Target& target) {
            constexpr std::string_view names[] = {"minecraft:husk",           "minecraft:zombie_villager",
                                                  "minecraft:donkey",         "minecraft:mule",
                                                  "minecraft:skeleton_horse", "minecraft:zombie_horse",
                                                  "minecraft:polar_bear",     "minecraft:llama"};
            return Animal189(target) || Zombie189(target) || OneOf(target.type, names);
        }
        constexpr bool Ageable1201(const Target& target) {
            constexpr std::string_view names[] = {"minecraft:zombified_piglin", "minecraft:zombie_villager",
                                                  "minecraft:piglin", "minecraft:drowned", "minecraft:husk"};
            return Animal189(target) || Zombie189(target) || OneOf(target.type, names);
        }

        // Animals of 1.8.9 send their age, which is below zero for a baby.
        constexpr std::optional<int32_t> NegativeAge(int32_t age) {
            return age < 0;
        }
        constexpr std::optional<int32_t> KnownWood(int32_t type) {
            return type >= 0 && type <= 5 ? std::optional(type) : std::nullopt;
        }
        constexpr std::optional<int32_t> OptionalActor(int32_t encoded) {
            return encoded ? encoded - 1 : -1;
        }

        namespace v189 {
            enum Type : uint8_t { Byte, Short, Int, Float, String, Slot };

            inline constexpr MetadataRow rows[] = {
                {0, Byte, Kind::Flags},
                {1, Short, Kind::Air},
                {2, String, Kind::Name},
                {3, Byte, Kind::NameShown},
                {6, Float, Kind::Health},
                {8, Slot, Kind::FramedItem, ItemFrame},
                {9, Byte, Kind::FrameRotation, ItemFrame},
                {10, Byte, Kind::ArmorStand, ArmorStand},
                {10, Byte, Kind::SkinParts, Player},
                {10, Slot, Kind::Item, Item},
                {12, Byte, Kind::Baby, Zombie189},
                {12, Byte, Kind::Baby, Animal189, NegativeAge},
                {16, Byte, Kind::Wool, Sheep},
                {16, Byte, Kind::SlimeSize, Slime},
                {13, Byte, Kind::WitherSkeleton, Skeleton},
                {16, Int, Kind::ElderGuardian, Guardian, ElderBit},
                {23, String, Kind::CommandText, Minecart},
                {24, String, Kind::CommandOutput, Minecart},
            };
            inline constexpr MetadataFlagBit flags[] = {{0x01, OnFire},    {0x02, Sneaking},
                                                        {0x04, Riding},    {0x08, Sprinting},
                                                        {0x10, UsingItem}, {0x20, Invisible}};
        }

        namespace v1122 {
            using enum java::v1122::MetadataType;

            constexpr MetadataRow Row(uint8_t index, java::v1122::MetadataType type, Kind kind,
                                      bool (*applies)(const Target&) = nullptr,
                                      std::optional<int32_t> (*convert)(int32_t) = nullptr) {
                return {index, static_cast<uint8_t>(type), kind, applies, convert};
            }

            inline constexpr MetadataRow rows[] = {
                Row(0, Byte, Kind::Flags),
                Row(1, VarInt, Kind::Air),
                Row(2, String, Kind::Name),
                Row(3, Boolean, Kind::NameShown),
                Row(6, Byte, Kind::ActiveHand, Living),
                Row(6, Slot, Kind::Item, metadata::Item),
                Row(6, Slot, Kind::FramedItem, ItemFrame),
                Row(7, Float, Kind::Health, Living),
                Row(7, VarInt, Kind::FrameRotation, ItemFrame),
                Row(7, VarInt, Kind::RocketTarget, Rocket),
                Row(9, VarInt, Kind::BoatType, Boat, KnownWood),
                Row(10, Boolean, Kind::LeftPaddle, Boat),
                Row(11, Boolean, Kind::RightPaddle, Boat),
                Row(11, Byte, Kind::ArmorStand, metadata::ArmorStand),
                Row(12, Boolean, Kind::Baby, Ageable1122),
                Row(12, VarInt, Kind::SlimeSize, Slime),
                Row(13, Byte, Kind::SkinParts, Player),
                Row(13, Byte, Kind::Wool, Sheep),
            };
            inline constexpr MetadataFlagBit flags[] = {
                {0x01, OnFire}, {0x02, Sneaking}, {0x08, Sprinting}, {0x20, Invisible}, {0x80, Gliding}};
        }

        namespace v1201 {
            enum Type : uint8_t {
                Byte = 0,
                VarInt = 1,
                Float = 3,
                OptionalChat = 6,
                Slot = 7,
                Boolean = 8,
                OptionalVarInt = 19,
                Pose = 20
            };

            inline constexpr MetadataRow rows[] = {
                {0, Byte, Kind::Flags},
                {1, VarInt, Kind::Air},
                {2, OptionalChat, Kind::Name},
                {3, Boolean, Kind::NameShown},
                {5, Boolean, Kind::NoGravity, Boat},
                {6, Pose, Kind::Pose, Player},
                {8, Byte, Kind::ActiveHand, Player},
                {8, Slot, Kind::Item, metadata::Item},
                {8, Slot, Kind::FramedItem, ItemFrame},
                {9, VarInt, Kind::FrameRotation, ItemFrame},
                {9, Float, Kind::Health},
                {9, OptionalVarInt, Kind::RocketTarget, Rocket, OptionalActor},
                {11, VarInt, Kind::BoatType, Boat},
                {12, Boolean, Kind::LeftPaddle, Boat},
                {13, Boolean, Kind::RightPaddle, Boat},
                {15, Byte, Kind::ArmorStand, ArmorStand},
                {16, VarInt, Kind::SlimeSize, Slime},
                {16, Boolean, Kind::Baby, Ageable1201},
                {17, Byte, Kind::SkinParts, Player},
                {17, Byte, Kind::Wool, Sheep},
            };
            inline constexpr MetadataFlagBit flags[] = {{0x01, OnFire},    {0x02, Sneaking},
                                                        {0x08, Sprinting}, {0x10, Swimming},
                                                        {0x20, Invisible}, {0x80, Gliding}};
        }
    }

    inline constexpr MetadataTable kMetadata189{metadata::v189::rows, metadata::v189::flags};
    inline constexpr MetadataTable kMetadata1122{metadata::v1122::rows, metadata::v1122::flags};
    inline constexpr MetadataTable kMetadata1201{metadata::v1201::rows, metadata::v1201::flags};

    template <class Entry>
    std::vector<ActorField> ActorFields(const std::vector<Entry>& entries, const MetadataTable& table,
                                        const MetadataTarget& target) {
        std::vector<ActorField> fields;
        for (const auto& entry : entries) {
            const auto row = std::ranges::find_if(table.rows, [&](const MetadataRow& candidate) {
                return candidate.index == entry.index &&
                       candidate.type == static_cast<uint32_t>(entry.type) &&
                       (!candidate.applies || candidate.applies(target));
            });
            if (row == table.rows.end())
                continue;

            const auto value = row->convert ? row->convert(entry.integer) : std::optional(entry.integer);
            if (!value)
                continue;

            ActorField field{row->kind, *value, 0, entry.real, entry.text, entry.item};
            if (row->kind == ActorFieldKind::Flags) {
                field.integer = 0;
                for (const auto& [bit, flag] : table.flags) {
                    field.sent |= flag;
                    if (entry.integer & bit)
                        field.integer |= flag;
                }
            }
            fields.push_back(std::move(field));
        }
        return fields;
    }
}
