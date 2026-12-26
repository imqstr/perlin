#include "client/systems/entity/ActorLook.hpp"
#include "client/systems/entity/MinecartCargo.hpp"

#include <gtest/gtest.h>

using namespace perlin::entity;

TEST(ActorLook, FollowsTheTypeAndEdition) {
    for (const bool java : {false, true}) {
        const auto look = [&](const char* type) {
            return ResolveActorLook(type, java);
        };
        EXPECT_EQ(look("minecraft:cow").model, ActorModel::Rig) << "an ordinary mob uses its rig";
        EXPECT_FALSE(look("minecraft:cow").Vehicle());
        EXPECT_TRUE(look("minecraft:tnt").Block()) << "TNT and falling blocks are drawn as blocks";
        EXPECT_TRUE(look("minecraft:falling_block").Block());
        EXPECT_TRUE(look("minecraft:painting").WallHung()) << "paintings and frames hang on walls";
        EXPECT_TRUE(look("minecraft:glow_item_frame").WallHung());
        EXPECT_EQ(look("minecraft:minecart").mount, Mount::Minecart) << "vehicles keep their kind";
        EXPECT_EQ(look("minecraft:hopper_minecart").mount, Mount::CargoMinecart);
        EXPECT_EQ(look("minecraft:chest_boat").mount, Mount::ChestBoat);
        EXPECT_EQ(look("server:my_minecart").mount, Mount::CargoMinecart)
            << "server vehicles are recognised by name";
        EXPECT_EQ(look("server:boat_red").mount, Mount::OtherVehicle);
        EXPECT_EQ(look("minecraft:cushion").playerSeatDrop, 0.35) << "cushions seat lower and cast no shadow";
        EXPECT_FALSE(look("minecraft:cushion").blobShadow);
        EXPECT_TRUE(look("minecraft:arrow").predictedFlight)
            << "projectiles stay visible outside the reached sections";
        EXPECT_FALSE(look("minecraft:cow").predictedFlight);
        EXPECT_EQ(look("minecraft:player").nativeActions, !java)
            << "only Bedrock players use the native actions and the shared crowd pose";
        EXPECT_EQ(look("minecraft:player").crowdPose, !java);
        EXPECT_EQ(look("minecraft:tnt").centredOnCarrier, !java) << "only Bedrock centres carried TNT";
    }
    EXPECT_TRUE(ResolveActorLook("minecraft:shulker_bullet", false).predictedFlight) << "Bedrock bullets fly";
}

TEST(ActorLook, MinecartsCarryTheirBlock) {
    using perlin::entity::CargoCell;
    using perlin::entity::ResolveActorLook;
    EXPECT_TRUE(ResolveActorLook("minecraft:minecart", false).cargo.empty());
    const auto chest = ResolveActorLook("minecraft:chest_minecart", false);
    EXPECT_EQ(chest.cargo, "minecraft:chest");
    EXPECT_EQ(ResolveActorLook("minecraft:hopper_minecart", false).cargo, "minecraft:hopper");
    EXPECT_EQ(ResolveActorLook("minecraft:tnt_minecart", true).cargo, "minecraft:tnt");
    EXPECT_EQ(ResolveActorLook("minecraft:command_block_minecart", false).cargo, "minecraft:command_block");

    const glm::mat4 cell = CargoCell(chest.cargoHeight);
    const glm::vec3 bottom(cell * glm::vec4(0.5f, 0.0f, 0.5f, 1.0f)),
        top(cell * glm::vec4(0.5f, 1.0f, 0.5f, 1.0f));
    EXPECT_LT(glm::distance(bottom, glm::vec3(0, 6, 0)), 1e-4f)
        << "the chest stands in the middle of the cart";
    EXPECT_LT(glm::distance(top, glm::vec3(0, 18, 0)), 1e-4f) << "three quarters of a block high";
    EXPECT_LT(glm::determinant(glm::mat3(cell)), 0.0f) << "the mirrored model must not mirror the block";
}
