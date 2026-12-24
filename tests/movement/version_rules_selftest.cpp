#include "client/systems/multiplayer/session/VersionRules.hpp"
#include "world/item/Items.hpp"
#include "world/movement/PlayerPhysics.hpp"

#include <gtest/gtest.h>
#include <cmath>

using namespace perlin;
using namespace perlin::session;

namespace {

    float eye(const VersionRules& rules, const EyePose& pose) {
        return rules.eyeHeight(physics::State{}, pose);
    }
}

TEST(VersionRules, EyeHeightDependsOnThePose) {
    const auto& java189 = javaRules(java::Version::Release189);
    const auto& java1122 = javaRules(java::Version::Release1122);
    const auto& java1201 = javaRules(java::Version::Release1201);

    for (const auto* rules : {&bedrockRules, &java189, &java1122, &java1201}) {
        EXPECT_EQ(eye(*rules, {}), rules->standingEye) << "an upright player sees from the standing height";
        EXPECT_EQ(eye(*rules, {.sleeping = true}), 0.2f) << "a sleeping player sees from the bed";
    }
    for (const auto* rules : {&bedrockRules, &java1122, &java1201}) {
        EXPECT_EQ(eye(*rules, {.gliding = true}), 0.4f) << "a gliding player sees from the body";
    }

    EXPECT_EQ(eye(bedrockRules, {.sneaking = true}), 1.62001f - 0.35f) << "Bedrock lowers a sneaking player";
    EXPECT_EQ(eye(java189, {.sneaking = true}), 1.62f - 0.08f) << "1.8.9 lowers the eyes slightly";
    EXPECT_EQ(eye(java1122, {.sneaking = true}), 1.62f - 0.08f) << "1.12.2 lowers the eyes slightly";
    EXPECT_EQ(eye(java1201, {.sneaking = true}), 1.27f) << "1.20.1 lowers a sneaking player";
    EXPECT_EQ(eye(java1122, {.sneaking = true, .gliding = true}), 1.62f - 0.08f)
        << "sneaking wins over gliding in 1.12.2";
    EXPECT_EQ(eye(java1201, {.sneaking = true, .gliding = true}), 0.4f)
        << "gliding wins over sneaking in 1.20.1";
}

TEST(VersionRules, JavaVersionsDifferInHandsMenusAndWorldHeight) {
    const auto& java189 = javaRules(java::Version::Release189);
    const auto& java1122 = javaRules(java::Version::Release1122);
    const auto& java1201 = javaRules(java::Version::Release1201);

    EXPECT_FALSE(java189.offhand) << "1.8.9 has one hand and no attack cooldown";
    EXPECT_FALSE(java189.attackCooldown);
    EXPECT_TRUE(java1122.offhand) << "1.12.2 has two hands and an attack cooldown";
    EXPECT_TRUE(java1122.attackCooldown);
    EXPECT_TRUE(java1201.offhand) << "1.20.1 has two hands and an attack cooldown";
    EXPECT_TRUE(java1201.attackCooldown);
    EXPECT_EQ(bedrockRules.advancements, AdvancementsScreen::None)
        << "a Bedrock pause menu has world options and no advancements";
    EXPECT_TRUE(bedrockRules.worldOptions);
    EXPECT_EQ(java189.advancements, AdvancementsScreen::None)
        << "the 1.8.9 pause menu has neither advancements nor statistics";
    EXPECT_FALSE(java189.statistics);
    EXPECT_EQ(java1122.advancements, AdvancementsScreen::List) << "the 1.12.2 pause menu lists advancements";
    EXPECT_FALSE(java1122.statistics);
    EXPECT_EQ(java1201.advancements, AdvancementsScreen::Tree)
        << "the 1.20.1 pause menu has the advancement tree and statistics";
    EXPECT_TRUE(java1201.statistics);
    EXPECT_EQ(java1122.topY, 255) << "1.20.1 raises the build limit";
    EXPECT_EQ(java1201.topY, 319);
    EXPECT_EQ(java1122.bottomY, 0) << "1.20.1 lowers the bottom of the world";
    EXPECT_EQ(java1201.bottomY, -64);
}

TEST(VersionRules, EveryEditionHasItsOwnPlayerModelAndHud) {
    const auto& java189 = javaRules(java::Version::Release189);
    const auto& java1122 = javaRules(java::Version::Release1122);
    const auto& java1201 = javaRules(java::Version::Release1201);

    EXPECT_EQ(bedrockRules.playerModel, PlayerModel::Bedrock)
        << "every version poses players with its own model";
    EXPECT_EQ(java189.playerModel, PlayerModel::Java189);
    EXPECT_EQ(java1122.playerModel, PlayerModel::Java1122);
    EXPECT_EQ(java1201.playerModel, PlayerModel::Java1201);
    EXPECT_TRUE(bedrockRules.emotes) << "Bedrock has emotes and its own enchantment IDs";
    EXPECT_EQ(bedrockRules.depthStrider, 7);
    for (const auto* rules : {&java189, &java1122, &java1201}) {
        EXPECT_FALSE(rules->emotes) << "Java has no emotes and numbers depth strider 8";
        EXPECT_EQ(rules->depthStrider, 8);
    }
    EXPECT_EQ(bedrockRules.hud, ui::HudStyle::Bedrock) << "a Bedrock session shows the Bedrock HUD";
    EXPECT_TRUE(bedrockRules.waitsForSpawnTerrain)
        << "Bedrock shows a world once the terrain around the player is there";
    EXPECT_TRUE(bedrockRules.keepsPictureBetweenWorlds);
    EXPECT_TRUE(bedrockRules.bedrockPoses)
        << "Bedrock actors use its poses, block the player and hide spectators";
    EXPECT_TRUE(bedrockRules.solidActors);
    EXPECT_TRUE(bedrockRules.hidesSpectators);
    for (const auto* rules : {&java189, &java1122, &java1201}) {
        EXPECT_EQ(rules->hud, ui::HudStyle::Java) << "a Java session shows the Java HUD";
        EXPECT_FALSE(rules->waitsForSpawnTerrain) << "Java shows a world as soon as the player is placed";
        EXPECT_FALSE(rules->keepsPictureBetweenWorlds);
        EXPECT_TRUE(rules->wholeMouseCounts)
            << "Java turns by whole mouse counts, keeps every tick and completes chat on the server";
        EXPECT_TRUE(rules->catchesUpLongFrames);
        EXPECT_TRUE(rules->serverCompletion);
    }
}

TEST(VersionRules, BedrockRulesDifferFromJavaRules) {
    const auto& java189 = javaRules(java::Version::Release189);
    const auto& java1122 = javaRules(java::Version::Release1122);
    const auto& java1201 = javaRules(java::Version::Release1201);

    EXPECT_EQ(bedrockRules.shulkerLid.step, 0.05f) << "a Bedrock shulker box needs twice as long to open";
    EXPECT_EQ(java1201.shulkerLid.step, 0.1f);
    EXPECT_FALSE(bedrockRules.everyUseSlows) << "Bedrock only slows the player for some items";
    EXPECT_FALSE(bedrockRules.scoreboardNameTags) << "Bedrock name tags come from the actor";
    EXPECT_FALSE(bedrockRules.fixedBiomeClimate) << "a Bedrock server can send its climate";
    EXPECT_FALSE(bedrockRules.respawnReplacesWorld) << "a Bedrock respawn stays in its world";
    EXPECT_TRUE(bedrockRules.ticksBeforeSpawn) << "the Bedrock world ticks behind the loading screen";
    EXPECT_TRUE(bedrockRules.limitsAdventureOutline) << "Bedrock only outlines blocks an adventurer can use";
    for (const auto* rules : {&java189, &java1122, &java1201}) {
        EXPECT_TRUE(rules->everyUseSlows) << "using any item slows a Java player";
        EXPECT_TRUE(rules->scoreboardNameTags) << "scoreboard teams decide which Java name tags show";
        EXPECT_TRUE(rules->fixedBiomeClimate) << "a Java server does not send a climate";
        EXPECT_TRUE(rules->respawnReplacesWorld) << "a Java respawn is a new world in the same dimension";
        EXPECT_FALSE(rules->limitsAdventureOutline) << "Java outlines every block in adventure mode";
        EXPECT_FALSE(rules->ticksBeforeSpawn) << "a Java player starts its clock with the world";
    }
}

TEST(VersionRules, OnlyJava189SettlesUseInTheTick) {
    const auto& java189 = javaRules(java::Version::Release189);
    const auto& java1122 = javaRules(java::Version::Release1122);
    const auto& java1201 = javaRules(java::Version::Release1201);
    EXPECT_TRUE(java189.settlesUseInTick) << "only 1.8.9 ends an item use at the end of the tick";
    EXPECT_FALSE(java1122.settlesUseInTick);
    EXPECT_FALSE(java1201.settlesUseInTick);
    EXPECT_EQ(java189.presence, PlayerPresence::Listed)
        << "1.8.9 loses its player with the chunk and 1.20.1 waits for the chunk";
    EXPECT_EQ(java1122.presence, PlayerPresence::Always);
    EXPECT_EQ(java1201.presence, PlayerPresence::LoadedChunk);
}

TEST(VersionRules, PickingPrefersBlocksOrEntities) {
    const auto& java189 = javaRules(java::Version::Release189);
    const auto& java1122 = javaRules(java::Version::Release1122);
    const auto& java1201 = javaRules(java::Version::Release1201);

    EXPECT_TRUE(bedrockRules.pick.entityNeedsLead) << "Bedrock prefers the block at the same distance";
    EXPECT_FALSE(bedrockRules.pick.farEntityCoversBlock);
    for (const auto* rules : {&java189, &java1122, &java1201}) {
        EXPECT_TRUE(rules->pick.farEntityCoversBlock)
            << "a Java entity out of reach covers the block behind it";
        EXPECT_FALSE(rules->pick.entityNeedsLead);
        EXPECT_EQ(rules->pick.entityMargin("minecraft:fireball"), 1.0) << "a Java fireball is easy to hit";
    }
    EXPECT_FALSE(java189.pick.entityMargin("minecraft:arrow")) << "the 1.8.9 crosshair passes through arrows";
    EXPECT_EQ(java1122.pick.entityMargin("minecraft:zombie"), 0.0) << "1.12.2 picks the entity's own box";
}

TEST(VersionRules, CatchesUpOnMissedTicks) {
    const auto& java189 = javaRules(java::Version::Release189);
    const auto& java1122 = javaRules(java::Version::Release1122);
    const auto& java1201 = javaRules(java::Version::Release1201);

    double clock = 0.0;
    EXPECT_EQ(bedrockRules.dueTicks(clock, 0.08), 1) << "a tick leaves the rest of the frame on the clock";
    EXPECT_NEAR(clock, 0.03, 1e-9);
    EXPECT_EQ(bedrockRules.dueTicks(clock, 5.0), 2) << "Bedrock catches up on a tenth of a second at most";
    clock = 0.0;
    EXPECT_EQ(java189.dueTicks(clock, 0.7), 10) << "Java catches up on ten ticks at most";
    EXPECT_EQ(java1122.dueTicks(clock, 0.02), 0) << "the Java clock adds up short frames";
    EXPECT_EQ(java1201.dueTicks(clock, 0.04), 1);
}

TEST(VersionRules, ItemsWearOutByTheEdition) {
    const auto durability = [](const VersionRules& rules, const char* item) {
        return rules.maxDurability(items::find(item));
    };
    EXPECT_EQ(durability(bedrockRules, "fishing_rod"), 384);
    EXPECT_EQ(durability(bedrockRules, "carrot_on_a_stick"), 26);
    EXPECT_EQ(durability(bedrockRules, "crossbow"), 464);
    EXPECT_EQ(durability(bedrockRules, "bow"), 384);
    for (const auto version :
         {java::Version::Release189, java::Version::Release1122, java::Version::Release1201}) {
        SCOPED_TRACE(static_cast<int>(version));
        const auto& rules = javaRules(version);
        EXPECT_EQ(durability(rules, "fishing_rod"), 64);
        EXPECT_EQ(durability(rules, "carrot_on_a_stick"), 25);
        EXPECT_EQ(durability(rules, "crossbow"), 465);
        EXPECT_EQ(durability(rules, "bow"), 384);
    }
}
