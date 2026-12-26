#include "client/systems/entity/ActorLook.hpp"

#include "client/systems/actor/ProjectileMotion.hpp"

#include <unordered_map>

namespace perlin::entity {
    namespace {
        const std::unordered_map<std::string_view, ActorLook> kLooks{
            {"minecraft:falling_block", {.model = ActorModel::FallingBlock}},
            {"minecraft:tnt", {.model = ActorModel::PrimedTnt}},
            {"minecraft:xp_orb", {.model = ActorModel::ExperienceOrb}},
            {"minecraft:painting", {.model = ActorModel::Painting}},
            {"minecraft:item_frame", {.model = ActorModel::ItemFrame}},
            {"minecraft:glow_item_frame", {.model = ActorModel::ItemFrame}},

            {"minecraft:boat", {.mount = Mount::Boat}},
            {"minecraft:chest_boat", {.mount = Mount::ChestBoat}},
            {"minecraft:minecart", {.mount = Mount::Minecart}},
            {"minecraft:chest_minecart",
             {.mount = Mount::CargoMinecart, .cargo = "minecraft:chest", .cargoHeight = 8}},
            {"minecraft:hopper_minecart",
             {.mount = Mount::CargoMinecart, .cargo = "minecraft:hopper", .cargoHeight = 1}},
            {"minecraft:tnt_minecart", {.mount = Mount::CargoMinecart, .cargo = "minecraft:tnt"}},
            {"minecraft:command_block_minecart",
             {.mount = Mount::CargoMinecart, .cargo = "minecraft:command_block"}},

            {"minecraft:cushion", {.playerSeatDrop = 0.35, .blobShadow = false}},
            {"minecraft:armor_stand", {.labelAtSentHeight = true, .labelWhileHidden = true}},
            {"minecraft:lightning_bolt", {.lightning = true}},
            {"minecraft:guardian", {.watchesTarget = true}},
            {"minecraft:elder_guardian", {.watchesTarget = true}},

            {"minecraft:arrow", {.lodges = true}},
            {"minecraft:spectral_arrow", {.lodges = true}},
            {"minecraft:thrown_trident", {.lodges = true}},
            {"minecraft:fishing_hook", {.facesCamera = true, .fishingLine = true}},
            {"minecraft:snowball", {.facesCamera = true}},
            {"minecraft:egg", {.facesCamera = true}},
            {"minecraft:ender_pearl", {.facesCamera = true}},
            {"minecraft:splash_potion", {.facesCamera = true}},
            {"minecraft:lingering_potion", {.facesCamera = true}},
            {"minecraft:xp_bottle", {.facesCamera = true}},
            {"minecraft:fireball", {.facesCamera = true}},
            {"minecraft:small_fireball", {.facesCamera = true}},
            {"minecraft:dragon_fireball", {.facesCamera = true}},
            {"minecraft:eye_of_ender_signal", {.facesCamera = true}},
        };

        // Servers name their own vehicles.
        Mount MountByName(std::string_view type) {
            if (type.ends_with("minecart"))
                return Mount::CargoMinecart;
            return type.contains("boat") || type.contains("minecart") ? Mount::OtherVehicle : Mount::Seat;
        }
    }

    ActorLook ResolveActorLook(std::string_view type, bool javaEdition) {
        ActorLook look;
        if (const auto known = kLooks.find(type); known != kLooks.end())
            look = known->second;
        else
            look.mount = MountByName(type);
        look.predictedFlight = motion::Profile(type, javaEdition).has_value();
        look.nativeActions = !javaEdition;
        look.crowdPose = !javaEdition && type == "minecraft:player";
        look.centredOnCarrier = !javaEdition && look.model == ActorModel::PrimedTnt;
        return look;
    }
}
