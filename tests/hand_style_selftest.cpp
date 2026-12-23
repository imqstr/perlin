#include "client/systems/attachable/AnimationStyle.hpp"
#include "client/systems/hand/HandRules.hpp"
#include "client/systems/hand/JavaHandPose.hpp"
#include "client/systems/hand/PoseMath.hpp"

#include <cmath>
#include <cstdio>
#include <functional>

using namespace perlin;
using namespace perlin::hand;

namespace {
    int checks = 0, failures = 0;

    void check(bool condition, const char* behaviour) {
        ++checks;
        if (!condition) {
            ++failures;
            std::printf("FAIL: %s\n", behaviour);
        }
    }

    ui::HudItem stack(const char* name) {
        ui::HudItem item;
        item.name = name;
        item.count = 1;
        return item;
    }

    ItemKind kindOf(const char* name, int aux = 0) {
        return itemLook(name, aux).kind;
    }

    TickIn holding(const Rules& rules, const char* main, const char* off = "") {
        TickIn in;
        in.rules = &rules;
        in.main = stack(main);
        in.off = stack(off);
        return in;
    }

    ItemUse use(const TickIn& in, int drawnTicks = 0) {
        const ui::HudItem& user = in.useOff ? in.off : in.main;
        return in.rules->use(in, itemLook(user.name, user.aux), drawnTicks);
    }

    bool close(const glm::mat4& a, const glm::mat4& b) {
        for (int column = 0; column < 4; ++column) {
            for (int row = 0; row < 4; ++row) {
                if (!(std::abs(a[column][row] - b[column][row]) < 1e-4f)) {
                    return false;
                }
            }
        }
        return true;
    }

    void itemLooks() {
        check(kindOf("minecraft:bow") == ItemKind::Bow && kindOf("minecraft:filled_map") == ItemKind::Map,
              "an item is known by its identifier");
        check(kindOf("minecraft:bread") == ItemKind::Food && kindOf("minecraft:stone") == ItemKind::Plain,
              "food is known by the food table");
        check(kindOf("minecraft:skull", 4) == ItemKind::Skull &&
                  kindOf("minecraft:skull", 5) == ItemKind::Plain,
              "the dragon head is not a skull in the hand");
        const ItemLook sword = itemLook("foo:big_sword", 0);
        check(sword.tool && sword.sword && !sword.rod, "a sword of a server pack is held like a sword");
        check(itemLook("minecraft:iron_pickaxe", 0).tool && !itemLook("minecraft:iron_pickaxe", 0).sword,
              "a pickaxe is a tool and cannot block");
        check(itemLook("minecraft:fishing_rod", 0).rod, "a fishing rod points forwards");
        check(itemLook("minecraft:iron_spear", 0).spear && !itemLook("foo:odd_spear", 0).spear &&
                  kindOf("foo:odd_spear") == ItemKind::Spear,
              "only the game's own spears have a timing");
        for (const char* name :
             {"minecraft:shield", "minecraft:trident", "minecraft:crossbow", "minecraft:spyglass",
              "minecraft:goat_horn", "minecraft:brush", "minecraft:stone_spear"}) {
            check(itemLook(name, 0).afterJava189(), "newer items have no Java 1.8.9 pose");
        }
        for (const char* name : {"minecraft:bow", "minecraft:filled_map", "minecraft:zombie_head",
                                 "minecraft:apple", "minecraft:stone"}) {
            check(!itemLook(name, 0).afterJava189(), "older items have a Java 1.8.9 pose");
        }
    }

    void bedrockUse() {
        TickIn in = holding(bedrockRules, "minecraft:bow", "minecraft:shield");
        in.usePressed = true;
        check(!use(in).drawing, "a press that the session did not accept draws nothing");
        in.useTicks = 0;
        check(use(in).drawing, "an accepted press draws the bow");
        in.usePressed = false;
        check(!use(in).drawing, "a released button lowers the bow");
        check(!use(in).shieldRaised, "the shield rests while standing");
        in.sneaking = true;
        check(use(in).shieldRaised, "sneaking raises the shield of either hand");

        for (const char* name : {"minecraft:brush", "minecraft:goat_horn", "minecraft:iron_spear"}) {
            TickIn tool = holding(bedrockRules, name);
            tool.usePressed = true;
            tool.useTicks = 3;
            check(use(tool).drawing, "Bedrock poses its own tools in use");
        }
        TickIn scope = holding(bedrockRules, "minecraft:spyglass");
        scope.usePressed = true;
        scope.useTicks = 0;
        check(use(scope).scoping && !use(scope).drawing, "a spyglass shows the scope");

        TickIn crossbow = holding(bedrockRules, "minecraft:crossbow");
        check(use(crossbow, 25).drawing, "a finished draw is held until the server loads the crossbow");
        check(!use(crossbow, 5).drawing, "an interrupted draw is lowered at once");
        check(!use(crossbow, 40).drawing, "a crossbow that is never loaded is lowered");
        crossbow.main.crossbow.projectile = CrossbowState::Projectile::Arrow;
        check(!use(crossbow, 25).drawing, "the loaded crossbow ends the draw");
    }

    void twoHandsUse() {
        TickIn in = holding(bedrockTwoHandsRules, "minecraft:stone", "minecraft:shield");
        in.sneaking = true;
        in.useTicks = 0;
        check(!use(in).shieldRaised, "with two hands sneaking does not raise the shield");
        in.useOff = true;
        check(use(in).shieldRaised, "with two hands the used shield is raised");

        in = holding(javaTwoHandsRules, "minecraft:diamond_sword", "minecraft:shield");
        in.usePressed = in.hasAmmo = true;
        in.useTicks = 0;
        check(!use(in).swordRaised && !use(in).shieldRaised, "a modern Java sword does not block");
        in.useOff = true;
        check(use(in).shieldRaised, "the off hand raises its shield");
        in = holding(javaTwoHandsRules, "minecraft:brush");
        in.useTicks = 0;
        check(!use(in).drawing, "Java has no pose for a brush in use");
    }

    void java189Use() {
        TickIn in = holding(java189Rules, "minecraft:diamond_sword");
        in.usePressed = in.hasAmmo = true;
        check(use(in).swordRaised, "a 1.8.9 sword blocks while the button is held");
        in.main = stack("minecraft:bow");
        check(use(in).drawing, "a 1.8.9 bow draws while the button is held");
        in.hasAmmo = false;
        check(!use(in).drawing, "a 1.8.9 bow needs an arrow");
    }

    void swings() {
        const ItemLook spear = itemLook("minecraft:netherite_spear", 0);
        check(bedrockRules.swingTicks(spear) == 23 && bedrockRules.swingTicks({}) == 6,
              "a Bedrock spear swings at its own speed");
        check(java189Rules.swingTicks(spear) == 6, "every Java item swings at one speed");
    }

    void styles() {
        check(chooseStyle(bedrockRules, true) == Style::Bedrock &&
                  chooseStyle(bedrockTwoHandsRules, true) == Style::Bedrock,
              "Bedrock animations draw the Bedrock hand");
        check(chooseStyle(bedrockRules, false) == Style::Java189WithNewItems,
              "Java animations keep a pose for the items that 1.8.9 lacks");
        check(chooseStyle(java189Rules, false) == Style::Java189 &&
                  chooseStyle(javaTwoHandsRules, false) == Style::JavaTwoHands,
              "each Java version has its own hand");
        check(chooseStyle(java189Rules, true) == Style::JavaOnBedrockArm &&
                  chooseStyle(javaTwoHandsRules, true) == Style::JavaOnBedrockArm,
              "Java items can move on the Bedrock arm");
        anim::gFirstPersonStyle = 1;
        check(chooseStyle(bedrockRules, true) == Style::Java189WithNewItems,
              "a mod can ask for the Java hand");
        anim::gFirstPersonStyle = 2;
        check(chooseStyle(bedrockRules, false) == Style::BedrockModdedArm &&
                  chooseStyle(java189Rules, false) == Style::JavaOnModdedArm,
              "a mod can ask for the Bedrock arm");
        anim::gFirstPersonStyle = 0;
    }

    void poses() {
        const glm::mat4 one(1.0f);
        check(close(javaItem(one, {}), T(0.56f, -0.52f, -0.72f)), "a Java item rests at its place");
        check(close(javaItem(one, {.equip = 1.0f}), T(0.56f, -1.12f, -0.72f)),
              "a lowered item is off the screen");
        check(close(javaItem(one, {.pointsAhead = true}),
                    T(0.56f, -0.52f, -0.72f) * T(-0.641864f, 0.0f, 0.0f) * Ry(10.0f)),
              "a loaded crossbow points ahead at rest");
        check(close(javaItem(one, {.swing = 0.5f, .pointsAhead = true}), javaItem(one, {.swing = 0.5f})),
              "a loaded crossbow swings like any item");
        check(close(javaSpearUse(one, {}, "foo:odd_spear", 30.0f),
                    javaSpearUse(one, {}, "minecraft:iron_spear", 30.0f)),
              "a spear of a server pack moves like the iron one");

        using Pose = std::function<glm::mat4(const Motion&)>;
        const Pose mirrored[]{
            [&](const Motion& m) {
                return javaArm(one, m, false, 1.0f);
            },
            [&](const Motion& m) {
                return javaArm(one, m, true, 0.8f);
            },
            [&](const Motion& m) {
                return javaItem(one, m);
            },
            [&](const Motion& m) {
                return javaEating(one, m, 12.5f);
            },
            [&](const Motion& m) {
                return javaDrawing(one, m, ItemKind::Bow, 9.5f, 20.0f);
            },
            [&](const Motion& m) {
                return javaDrawing(one, m, ItemKind::Trident, 9.5f, 10.0f);
            },
            [&](const Motion& m) {
                return javaDrawing(one, m, ItemKind::Crossbow, 9.5f, 25.0f);
            },
            [&](const Motion& m) {
                return javaSpearUse(one, m, "minecraft:iron_spear", 40.0f);
            },
            [&](const Motion& m) {
                return javaSpearAttack(one, m.right, 0.3f);
            },
        };
        for (const Pose& pose : mirrored) {
            Motion motion{.swing = 0.3f, .equip = 0.2f, .right = true};
            const glm::mat4 right = pose(motion);
            motion.right = false;
            check(close(pose(motion), kMirrorX * right * kMirrorX), "the left hand mirrors the right one");
        }

        Java189Use drawing, eating, blocking;
        drawing.bowTicks = 7.5f;
        eating.eatRemaining = 20.0f;
        blocking.swordRaised = true;
        for (const Java189Use& held : {drawing, eating, blocking}) {
            check(close(java189Item(one, {.swing = 0.4f}, held), java189Item(one, {}, held)),
                  "a 1.8.9 item in use does not swing");
            check(!close(java189Item(one, {}, held), java189Item(one, {}, {})), "each use has its own pose");
        }
        check(!close(java189Item(one, {.swing = 0.4f}, {}), java189Item(one, {}, {})), "a 1.8.9 item swings");
    }
}

int main() {
    itemLooks();
    bedrockUse();
    twoHandsUse();
    java189Use();
    swings();
    styles();
    poses();
    std::printf("hand_style_selftest: %d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
