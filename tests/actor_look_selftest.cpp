#include "client/systems/entity/ActorLook.hpp"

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
