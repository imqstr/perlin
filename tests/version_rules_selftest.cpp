#include "client/systems/multiplayer/session/VersionRules.hpp"
#include "world/item/Items.hpp"
#include "world/movement/PlayerPhysics.hpp"

#include <cmath>
#include <cstdio>

using namespace perlin;
using namespace perlin::session;

namespace {
    int failures = 0;

    void check(bool ok, const char* what) {
        if (!ok) {
            std::printf("FAIL %s\n", what);
            ++failures;
        }
    }

    float eye(const VersionRules& rules, const EyePose& pose) {
        return rules.eyeHeight(physics::State{}, pose);
    }
}

int main() {
    const auto& java189 = javaRules(java::Version::Release189);
    const auto& java1122 = javaRules(java::Version::Release1122);
    const auto& java1201 = javaRules(java::Version::Release1201);

    for (const auto* rules : {&bedrockRules, &java189, &java1122, &java1201}) {
        check(eye(*rules, {}) == rules->standingEye, "an upright player sees from the standing height");
        check(eye(*rules, {.sleeping = true}) == 0.2f, "a sleeping player sees from the bed");
    }
    for (const auto* rules : {&bedrockRules, &java1122, &java1201}) {
        check(eye(*rules, {.gliding = true}) == 0.4f, "a gliding player sees from the body");
    }

    check(eye(bedrockRules, {.sneaking = true}) == 1.62001f - 0.35f, "Bedrock lowers a sneaking player");
    check(eye(java189, {.sneaking = true}) == 1.62f - 0.08f, "1.8.9 lowers the eyes slightly");
    check(eye(java1122, {.sneaking = true}) == 1.62f - 0.08f, "1.12.2 lowers the eyes slightly");
    check(eye(java1201, {.sneaking = true}) == 1.27f, "1.20.1 lowers a sneaking player");
    check(eye(java1122, {.sneaking = true, .gliding = true}) == 1.62f - 0.08f,
          "sneaking wins over gliding in 1.12.2");
    check(eye(java1201, {.sneaking = true, .gliding = true}) == 0.4f, "gliding wins over sneaking in 1.20.1");

    check(!java189.offhand && !java189.attackCooldown, "1.8.9 has one hand and no attack cooldown");
    check(java1122.offhand && java1122.attackCooldown, "1.12.2 has two hands and an attack cooldown");
    check(java1201.offhand && java1201.attackCooldown, "1.20.1 has two hands and an attack cooldown");
    const auto durability = [](const VersionRules& rules, const char* item) {
        return rules.maxDurability(items::find(item));
    };
    check(durability(bedrockRules, "fishing_rod") == 384 &&
              durability(bedrockRules, "carrot_on_a_stick") == 26 &&
              durability(bedrockRules, "crossbow") == 464 && durability(bedrockRules, "bow") == 384,
          "Bedrock items wear out by the Bedrock numbers");
    for (const auto* rules : {&java189, &java1122, &java1201}) {
        check(durability(*rules, "fishing_rod") == 64 && durability(*rules, "carrot_on_a_stick") == 25 &&
                  durability(*rules, "crossbow") == 465 && durability(*rules, "bow") == 384,
              "Java items wear out by the Java numbers");
    }
    check(bedrockRules.advancements == AdvancementsScreen::None && bedrockRules.worldOptions,
          "a Bedrock pause menu has world options and no advancements");
    check(java189.advancements == AdvancementsScreen::None && !java189.statistics,
          "the 1.8.9 pause menu has neither advancements nor statistics");
    check(java1122.advancements == AdvancementsScreen::List && !java1122.statistics,
          "the 1.12.2 pause menu lists advancements");
    check(java1201.advancements == AdvancementsScreen::Tree && java1201.statistics,
          "the 1.20.1 pause menu has the advancement tree and statistics");
    check(java1122.topY == 255 && java1201.topY == 319, "1.20.1 raises the build limit");
    check(java1122.bottomY == 0 && java1201.bottomY == -64, "1.20.1 lowers the bottom of the world");

    check(bedrockRules.playerModel == PlayerModel::Bedrock && java189.playerModel == PlayerModel::Java189 &&
              java1122.playerModel == PlayerModel::Java1122 && java1201.playerModel == PlayerModel::Java1201,
          "every version poses players with its own model");
    check(bedrockRules.emotes && bedrockRules.depthStrider == 7,
          "Bedrock has emotes and its own enchantment IDs");
    for (const auto* rules : {&java189, &java1122, &java1201}) {
        check(!rules->emotes && rules->depthStrider == 8, "Java has no emotes and numbers depth strider 8");
    }
    check(bedrockRules.hud == ui::HudStyle::Bedrock, "a Bedrock session shows the Bedrock HUD");
    check(bedrockRules.waitsForSpawnTerrain && bedrockRules.keepsPictureBetweenWorlds,
          "Bedrock shows a world once the terrain around the player is there");
    check(bedrockRules.bedrockPoses && bedrockRules.solidActors && bedrockRules.hidesSpectators,
          "Bedrock actors use its poses, block the player and hide spectators");
    for (const auto* rules : {&java189, &java1122, &java1201}) {
        check(rules->hud == ui::HudStyle::Java, "a Java session shows the Java HUD");
        check(!rules->waitsForSpawnTerrain && !rules->keepsPictureBetweenWorlds,
              "Java shows a world as soon as the player is placed");
        check(rules->wholeMouseCounts && rules->catchesUpLongFrames && rules->serverCompletion,
              "Java turns by whole mouse counts, keeps every tick and completes chat on the server");
    }

    check(bedrockRules.shulkerLid.step == 0.05f && java1201.shulkerLid.step == 0.1f,
          "a Bedrock shulker box needs twice as long to open");

    check(!bedrockRules.everyUseSlows, "Bedrock only slows the player for some items");
    check(!bedrockRules.scoreboardNameTags, "Bedrock name tags come from the actor");
    check(!bedrockRules.fixedBiomeClimate, "a Bedrock server can send its climate");
    check(!bedrockRules.respawnReplacesWorld, "a Bedrock respawn stays in its world");
    check(bedrockRules.limitsAdventureOutline, "Bedrock only outlines blocks an adventurer can use");
    for (const auto* rules : {&java189, &java1122, &java1201}) {
        check(rules->everyUseSlows, "using any item slows a Java player");
        check(rules->scoreboardNameTags, "scoreboard teams decide which Java name tags show");
        check(rules->fixedBiomeClimate, "a Java server does not send a climate");
        check(rules->respawnReplacesWorld, "a Java respawn is a new world in the same dimension");
        check(!rules->limitsAdventureOutline, "Java outlines every block in adventure mode");
    }
    check(java189.settlesUseInTick && !java1122.settlesUseInTick && !java1201.settlesUseInTick,
          "only 1.8.9 ends an item use at the end of the tick");
    check(java189.presence == PlayerPresence::Listed && java1122.presence == PlayerPresence::Always &&
              java1201.presence == PlayerPresence::LoadedChunk,
          "1.8.9 loses its player with the chunk and 1.20.1 waits for the chunk");

    check(bedrockRules.pick.entityNeedsLead && !bedrockRules.pick.farEntityCoversBlock,
          "Bedrock prefers the block at the same distance");
    for (const auto* rules : {&java189, &java1122, &java1201}) {
        check(rules->pick.farEntityCoversBlock && !rules->pick.entityNeedsLead,
              "a Java entity out of reach covers the block behind it");
        check(rules->pick.entityMargin("minecraft:fireball") == 1.0, "a Java fireball is easy to hit");
    }
    check(!java189.pick.entityMargin("minecraft:arrow"), "the 1.8.9 crosshair passes through arrows");
    check(java1122.pick.entityMargin("minecraft:zombie") == 0.0, "1.12.2 picks the entity's own box");

    double clock = 0.0;
    check(bedrockRules.dueTicks(clock, 0.08) == 1 && std::abs(clock - 0.03) < 1e-9,
          "a tick leaves the rest of the frame on the clock");
    check(bedrockRules.dueTicks(clock, 5.0) == 2, "Bedrock catches up on a tenth of a second at most");
    clock = 0.0;
    check(java189.dueTicks(clock, 0.7) == 10, "Java catches up on ten ticks at most");
    check(java1122.dueTicks(clock, 0.02) == 0 && java1201.dueTicks(clock, 0.04) == 1,
          "the Java clock adds up short frames");

    std::puts(failures ? "version rules selftest FAILED" : "version rules selftest ok");
    return failures ? 1 : 0;
}
