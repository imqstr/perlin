#include "client/systems/entity/ActorLook.hpp"

#include <cstdlib>
#include <iostream>

using namespace perlin::entity;

static void Check(bool ok, const char* what) {
    if (!ok) {
        std::cerr << what << '\n';
        std::exit(1);
    }
}

int main() {
    for (const bool java : {false, true}) {
        const auto look = [&](const char* type) {
            return ResolveActorLook(type, java);
        };
        Check(look("minecraft:cow").model == ActorModel::Rig && !look("minecraft:cow").Vehicle(),
              "an ordinary mob uses its rig");
        Check(look("minecraft:tnt").Block() && look("minecraft:falling_block").Block(),
              "TNT and falling blocks are drawn as blocks");
        Check(look("minecraft:painting").WallHung() && look("minecraft:glow_item_frame").WallHung(),
              "paintings and frames hang on walls");
        Check(look("minecraft:minecart").mount == Mount::Minecart &&
                  look("minecraft:hopper_minecart").mount == Mount::CargoMinecart &&
                  look("minecraft:chest_boat").mount == Mount::ChestBoat,
              "vehicles keep their kind");
        Check(look("server:my_minecart").mount == Mount::CargoMinecart &&
                  look("server:boat_red").mount == Mount::OtherVehicle,
              "server vehicles are recognised by name");
        Check(look("minecraft:cushion").playerSeatDrop == 0.35 && !look("minecraft:cushion").blobShadow,
              "cushions seat lower and cast no shadow");
        Check(look("minecraft:arrow").predictedFlight && !look("minecraft:cow").predictedFlight,
              "projectiles stay visible outside the reached sections");
        Check(look("minecraft:player").nativeActions == !java && look("minecraft:player").crowdPose == !java,
              "only Bedrock players use the native actions and the shared crowd pose");
        Check(look("minecraft:tnt").centredOnCarrier == !java, "only Bedrock centres carried TNT");
    }
    Check(ResolveActorLook("minecraft:shulker_bullet", false).predictedFlight, "Bedrock bullets fly");
}
