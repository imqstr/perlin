#pragma once
#include <algorithm>
#include <iterator>
#include <span>
#include <string_view>

namespace perlin::java {
    struct ActorType {
        int id;
        std::string_view name;
    };

    namespace actor_types {
        inline constexpr ActorType mobs[] = {
            {30, "minecraft:armor_stand"}, {53, "minecraft:giant"},         {63, "minecraft:ender_dragon"},
            {64, "minecraft:wither"},      {50, "minecraft:creeper"},       {51, "minecraft:skeleton"},
            {52, "minecraft:spider"},      {54, "minecraft:zombie"},        {55, "minecraft:slime"},
            {56, "minecraft:ghast"},       {57, "minecraft:zombie_pigman"}, {58, "minecraft:enderman"},
            {59, "minecraft:cave_spider"}, {60, "minecraft:silverfish"},    {61, "minecraft:blaze"},
            {62, "minecraft:magma_cube"},  {65, "minecraft:bat"},           {66, "minecraft:witch"},
            {67, "minecraft:endermite"},   {68, "minecraft:guardian"},      {90, "minecraft:pig"},
            {91, "minecraft:sheep"},       {92, "minecraft:cow"},           {93, "minecraft:chicken"},
            {94, "minecraft:squid"},       {95, "minecraft:wolf"},          {96, "minecraft:mooshroom"},
            {97, "minecraft:snow_golem"},  {98, "minecraft:ocelot"},        {99, "minecraft:iron_golem"},
            {100, "minecraft:horse"},      {101, "minecraft:rabbit"},       {120, "minecraft:villager"},
        };
        inline constexpr ActorType mobsSince19[] = {
            {4, "minecraft:elder_guardian"},
            {5, "minecraft:wither_skeleton"},
            {6, "minecraft:stray"},
            {23, "minecraft:husk"},
            {27, "minecraft:zombie_villager"},
            {28, "minecraft:skeleton_horse"},
            {29, "minecraft:zombie_horse"},
            {31, "minecraft:donkey"},
            {32, "minecraft:mule"},
            {34, "minecraft:evocation_illager"},
            {35, "minecraft:vex"},
            {36, "minecraft:vindicator"},
            {69, "minecraft:shulker"},
            {102, "minecraft:polar_bear"},
            {103, "minecraft:llama"},
            {105, "minecraft:parrot"},
        };
        inline constexpr ActorType objects[] = {
            {1, "minecraft:boat"},
            {2, "minecraft:item"},
            {10, "minecraft:minecart"},
            {50, "minecraft:tnt"},
            {51, "minecraft:ender_crystal"},
            {60, "minecraft:arrow"},
            {61, "minecraft:snowball"},
            {62, "minecraft:egg"},
            {63, "minecraft:fireball"},
            {64, "minecraft:small_fireball"},
            {65, "minecraft:ender_pearl"},
            {66, "minecraft:wither_skull"},
            {70, "minecraft:falling_block"},
            {71, "minecraft:item_frame"},
            {72, "minecraft:eye_of_ender_signal"},
            {73, "minecraft:splash_potion"},
            {75, "minecraft:xp_bottle"},
            {76, "minecraft:fireworks_rocket"},
            {77, "minecraft:leash_knot"},
            {78, "minecraft:armor_stand"},
            {90, "minecraft:fishing_hook"},
        };
        inline constexpr ActorType objectsSince19[] = {
            {67, "minecraft:shulker_bullet"},  {68, "minecraft:llama_spit"},
            {79, "minecraft:evocation_fang"},  {91, "minecraft:arrow"},
            {93, "minecraft:dragon_fireball"},
        };
    }

    constexpr std::string_view FindActorType(int id, std::span<const ActorType> types) {
        const auto found = std::ranges::find(types, id, &ActorType::id);
        return found == types.end() ? std::string_view{} : found->name;
    }
    constexpr std::string_view FindActorType(int id, std::span<const ActorType> types,
                                             std::span<const ActorType> added) {
        const auto name = FindActorType(id, types);
        return name.empty() ? FindActorType(id, added) : name;
    }
}
