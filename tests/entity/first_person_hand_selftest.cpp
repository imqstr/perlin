#include "client/systems/actor/EntityScale.hpp"
#include "client/systems/attachable/BedrockHandAnimation.hpp"
#include "client/systems/attachable/Geometry.hpp"
#include "client/systems/hand/HandMotion.hpp"
#include "client/systems/hand/HandRenderer.hpp"
#include "../support/TestData.hpp"
#include "util/FileIo.hpp"
#include "world/item/Items.hpp"

#include <glm/gtc/matrix_transform.hpp>
#include <gtest/gtest.h>

#include <cmath>
#include <filesystem>
#include <numbers>

using namespace perlin;
namespace hands = perlin::entity::bedrock;

namespace {
    constexpr float pi = std::numbers::pi_v<float>;
    const glm::vec3 X(1, 0, 0), Y(0, 1, 0), Z(0, 0, 1);

    glm::mat4 turn(float degrees, glm::vec3 axis) {
        return glm::rotate(glm::mat4(1), glm::radians(degrees), axis);
    }
    glm::mat4 move(glm::vec3 by) {
        return glm::translate(glm::mat4(1), by);
    }
    glm::mat4 grow(glm::vec3 by) {
        return glm::scale(glm::mat4(1), by);
    }
    glm::mat4 mirrored(const glm::mat4& m) {
        return grow({-1, 1, 1}) * m * grow({-1, 1, 1});
    }

    // How far a cube with this edge moves between two poses.
    float gap(const glm::mat4& a, const glm::mat4& b, float edge = 1) {
        float worst = 0;
        for (int corner = 0; corner < 8; ++corner) {
            const glm::vec4 p(edge * (corner & 1), edge * (corner >> 1 & 1), edge * (corner >> 2 & 1), 1);
            const float moved = glm::length(glm::vec3((a - b) * p));
            worst = std::isfinite(moved) ? std::max(worst, moved) : INFINITY;
        }
        return worst;
    }

    constexpr float modelPixel = entity::kBedrockPlayerModelScale / 16;
    const glm::mat4 model =
        move({0, modelPixel / 8 - 1.62001f, 0}) * grow({modelPixel, modelPixel, -modelPixel});

    // The poses of the pack that the game plays in first person.
    class Pack : public molang::Host {
    public:
        molang::Scope scope;
        std::string mainItem = "stick", offItem;
        bool offhand = false, blocking = false;
        float used = -1, maxUse = 72000, life = 0, walked = 0, offhandHeight = 1, speed = 0;
        const items::SpearTiming* spear = nullptr;

        static std::filesystem::path root() {
            return test::vanillaPack();
        }

        explicit Pack(bool slim) {
            scope.host = this;
            attachable::GeometryLibrary models;
            models.Load(file::Read(root() / "models/entity/humanoid.custom.geo.json"));
            if (const auto* body = models.Find("geometry.humanoid.custom")) {
                skeleton = *body;
            }
            for (auto& bone : skeleton.bones) {
                if (slim && (bone.name.contains("arm") || bone.name.contains("item"))) {
                    bone.pivot.y -= 0.5f;
                }
            }
            for (const char* name :
                 {"player_firstperson", "bow", "crossbow", "shield", "trident", "spyglass"}) {
                animations.LoadAnimations(
                    file::Read(root() / "animations" / (std::string(name) + ".animation.json")));
            }
            set("short_arm_offset_right", slim ? 0.5 : 0);
            set("short_arm_offset_left", slim ? 0.5 : 0);
            set("player_arm_height", 1);
            set("gliding_speed_value", 1);
            set("is_first_person", 1);
            set("bob_animation", 1);
            for (const char* name : {"attack_time", "is_using_vr", "is_vertical_splitscreen",
                                     "player_x_rotation", "is_horizontal_splitscreen"}) {
                set(name, 0);
            }
            run(root() / "entity/player.entity.json", "minecraft:client_entity", "initialize");
        }

        void set(const char* name, double value) {
            scope.variables.SetNumber(molang::Intern(name), value);
        }
        double get(const char* name) const {
            return scope.NumberVariable(name);
        }
        void prepare() {
            run(root() / "entity/player.entity.json", "minecraft:client_entity", "pre_animation");
        }
        void run(const std::filesystem::path& file, const char* kind, const char* script) {
            auto& code = scripts[file.string() + script];
            if (!code) {
                json::Value doc;
                std::string error, joined;
                EXPECT_TRUE(json::Value::Parse(file::Read(file), doc, error)) << error;
                const auto* list = doc.Find(kind)->Find("description")->Find("scripts")->Find(script);
                for (const auto& line : list->ArrayOrEmpty()) {
                    joined += line.StringOrEmpty() + "\n";
                }
                code = molang::Expr::Parse(joined);
            }
            code->Eval(scope);
        }
        void play(attachable::Pose& pose, const char* name, float time = 0) {
            const auto* animation = animations.Find(std::string("animation.") + name);
            ASSERT_NE(animation, nullptr) << name;
            attachable::Apply(*animation, scope, time, 1, pose);
        }

        // The controller `root` of the player, in its first-person state.
        attachable::Pose player(bool spearUse = false, bool spearAttack = false) {
            attachable::Pose pose;
            play(pose, "player.first_person.base_pose");
            play(pose, "player.first_person.breathing_bob");
            play(pose, blocking ? "player.first_person.shield_block" : "player.first_person.swap_item");
            const bool map = mainItem == "filled_map", twoHands = map && offItem.empty();
            if (get("attack_time") > 0 && !map && !spear) {
                play(pose, "player.first_person.attack_rotation");
            }
            if (!map) {
                play(pose, "player.first_person.empty_hand");
            }
            if (get("bob_animation") != 0) {
                play(pose, "player.first_person.walk");
            }
            if (twoHands) {
                play(pose, "player.first_person.map_hold");
                play(pose, "player.first_person.map_hold_attack");
            } else if (map) {
                play(pose, "player.first_person.map_hold_main_hand");
            }
            if (offItem == "filled_map") {
                play(pose, "player.first_person.map_hold_off_hand");
            }
            if (mainItem == "crossbow" && used > 0 && used < maxUse) {
                play(pose, "player.first_person.crossbow_equipped");
            }
            if (spear) {
                play(pose, spearUse      ? "player.first_person.melee_spear_use"
                           : spearAttack ? "player.first_person.melee_spear_attack"
                                         : "player.first_person.melee_spear_hold");
            }
            return pose;
        }

        // The frame of a bone of the player, at its pivot.
        glm::mat4 bone(const attachable::Pose& pose, const std::string& name) const {
            attachable::BoneWorlds worlds;
            attachable::ComputeBoneWorlds(skeleton, pose, worlds);
            return model * worlds.at(name) * move(pivot(name));
        }
        glm::vec3 pivot(const std::string& name) const {
            for (const auto& bone : skeleton.bones) {
                if (bone.name == name) {
                    return bone.pivot;
                }
            }
            return {};
        }

        bool Query(const std::string& name, const molang::Args& args, molang::Value& out) override {
            const auto number = [&](double value) {
                out = molang::Value::Num(value);
                return true;
            };
            if (name == "get_default_bone_pivot") {
                return number(pivot(args[0].s)[static_cast<int>(args[1].n)]);
            }
            if (name == "get_equipped_item_name") {
                const bool off = !args.empty() && args[0].isString && args[0].s == "off_hand";
                out = molang::Value::Str(off ? offItem : mainItem);
                return true;
            }
            if (molang::ItemUseQuery(name, args, out, used >= 0, offhand, used, maxUse)) {
                return true;
            }
            if (name == "walk_distance") {
                return number(walked);
            }
            if (name == "life_time") {
                return number(life);
            }
            // `used` runs through the ticks already.
            if (name == "frame_alpha") {
                return number(1);
            }
            if (name == "blocking") {
                return number(blocking);
            }
            if (name == "is_on_ground" || name == "is_alive") {
                return number(1);
            }
            if (name == "position_delta") {
                return number(args[0].n == 0 ? speed : 0);
            }
            if (name == "equipped_item_any_tag") {
                return number(spear != nullptr);
            }
            if (spear) {
                if (name == "kinetic_weapon_delay") {
                    return number(spear->raiseTicks);
                }
                if (name == "kinetic_weapon_dismount_duration") {
                    return number(spear->dismountTicks);
                }
                if (name == "kinetic_weapon_knockback_duration") {
                    return number(spear->knockbackTicks);
                }
                if (name == "kinetic_weapon_damage_duration") {
                    return number(spear->damageTicks);
                }
                if (name == "base_swing_duration") {
                    return number(spear->swingTicks / 20.0);
                }
            }
            return number(0);
        }
        bool Context(const std::string& name, molang::Value& out) override {
            if (name == "is_first_person") {
                out = molang::Value::Num(1);
            } else if (name == "player_offhand_arm_height") {
                out = molang::Value::Num(offhandHeight);
            } else if (name == "item_slot") {
                out = molang::Value::Str(offhand ? "off_hand" : "main_hand");
            } else {
                return false;
            }
            return true;
        }

    private:
        attachable::Geometry skeleton;
        attachable::AnimationLibrary animations;
        std::map<std::string, molang::ExprPtr> scripts;
    };

    // An attachable is turned around its own pivot. One that names its bone hangs 24 pixels lower.
    glm::mat4 hung(const glm::mat4& bone, const attachable::BoneXform& pose, glm::vec3 pivot, bool bound) {
        return bone * move(pose.position + pivot - glm::vec3(0, bound ? 24 : 0, 0)) *
               attachable::EulerZYX(pose.rotation) * grow(pose.scale);
    }

    class FirstPersonPack : public testing::TestWithParam<bool> {
    protected:
        void SetUp() override {
            if (Pack::root().empty()) {
                GTEST_SKIP() << "set PERLIN_VANILLA_PACK to the extracted vanilla resource pack";
            }
        }
        bool slim = GetParam();
        static constexpr float exact = 0.0002f;
        const glm::mat4 meshUp = grow({1, -1, 1});
        glm::mat4 walk(const Pack& pack) const {
            return move(hands::ArmWalk(pack.walked, static_cast<float>(pack.get("hand_bob")), slim));
        }
    };
    INSTANTIATE_TEST_SUITE_P(Arms, FirstPersonPack, testing::Bool());

    TEST_P(FirstPersonPack, ArmSwingsWalksAndDrops) {
        Pack pack(slim);
        pack.mainItem.clear();
        for (int step = 0; step <= 240; ++step) {
            const float swing = step < 200 ? step / 200.0f : 0, equip = step / 240.0f;
            pack.set("attack_time", swing);
            pack.set("player_arm_height", 1 - equip);
            pack.set("hand_bob", 0.1 * equip);
            pack.set("first_person_item_rotation_factor", std::sin((1 - swing) * pi));
            pack.walked = step * 0.02f;
            const auto expected = pack.bone(pack.player(), "rightarm") * meshUp;
            // The pack lifts a slim arm by half a pixel more for as long as it swings.
            const float hop = slim && swing > 0 ? modelPixel / 2 : 0;
            const auto arm = move({0, hop, 0}) * walk(pack) * hands::ArmTransform(swing, equip, false, slim);
            ASSERT_LT(gap(arm, expected, 12), 12 * exact) << step;
            ASSERT_LT(gap(hands::ArmTransform(swing, equip, true, slim),
                          mirrored(hands::ArmTransform(swing, equip, false, slim)), 12),
                      12 * exact);
        }
    }

    TEST_P(FirstPersonPack, StepsGrowAsAtSixtyFramesPerSecond) {
        Pack pack(slim);
        pack.life = 1;
        hand::StepStrength steps;
        for (int frame = 0; frame < 600; ++frame) {
            pack.speed = frame < 200 ? 0.06f : frame < 400 ? 0.3f : 0.0f;
            pack.prepare();
            steps.follow(pack.speed, 1 / 60.0f);
            ASSERT_NEAR(steps.value(), pack.get("hand_bob"), 0.00001f) << frame;
        }
    }

    TEST_P(FirstPersonPack, Maps) {
        for (const bool alone : {true, false}) {
            Pack pack(slim);
            pack.mainItem = "filled_map";
            pack.offItem = alone ? "" : "filled_map";
            for (int step = 0; step <= 200; ++step) {
                const float swing = step < 200 ? step / 200.0f : 0, pitch = step - 90.0f;
                pack.set("attack_time", swing);
                pack.set("player_x_rotation", pitch);
                pack.prepare();
                pack.set("hand_bob", 0.05);
                pack.walked = step * 0.02f;
                pack.set("player_arm_height", 0.7);
                const auto pose = pack.player();
                const auto map = hands::FirstPersonMapPose(pitch, swing, 0.3f, alone, false, slim);
                ASSERT_LT(gap(walk(pack) * map.rightArm, pack.bone(pose, "rightarm") * meshUp, 12),
                          12 * exact)
                    << step;
                if (alone) {
                    ASSERT_LT(gap(walk(pack) * map.leftArm, pack.bone(pose, "leftarm") * meshUp, 12),
                              12 * exact)
                        << step;
                } else {
                    const auto other = hands::FirstPersonMapPose(pitch, 0, 0, false, true, slim);
                    ASSERT_LT(gap(walk(pack) * other.leftArm, pack.bone(pose, "leftarm") * meshUp, 12),
                              12 * exact)
                        << step;
                }
                const auto left = hands::FirstPersonMapPose(pitch, swing, 0.3f, true, true, slim);
                const auto right = hands::FirstPersonMapPose(pitch, swing, 0.3f, true, false, slim);
                ASSERT_LT(gap(left.leftArm, mirrored(right.rightArm), 12), 12 * exact);
                ASSERT_LT(gap(left.rightArm, mirrored(right.leftArm), 12), 12 * exact);
                ASSERT_LT(gap(left.paper, mirrored(right.paper)), exact);
            }
        }
    }

    TEST_P(FirstPersonPack, BowAndTrident) {
        for (const bool bow : {true, false}) {
            Pack pack(slim);
            pack.mainItem = bow ? "bow" : "trident";
            const auto script =
                Pack::root() / (bow ? "attachables/bow.json" : "attachables/trident.entity.json");
            for (int step = -20; step <= 600; ++step) {
                pack.used = step < 0 ? -1 : step / 20.0f;
                pack.life = 3 + step / 400.0f;
                const float swing = step < 100 ? (step + 20) / 120.0f : 0;
                pack.set("attack_time", swing);
                pack.prepare();
                pack.set("short_arm_offset_right", 0);
                pack.set("bob_animation", 0);
                pack.run(script, "minecraft:attachable", "pre_animation");
                attachable::Pose item;
                const bool using_ = pack.used >= 0;
                if (bow) {
                    pack.play(item, "bow.wield");
                    if (using_) {
                        pack.play(item, "bow.wield_first_person_pull");
                    }
                } else {
                    pack.play(item, "trident.wield_first_person");
                    if (using_) {
                        pack.play(item, "trident.wield_first_person_raise");
                        pack.play(item, "trident.wield_first_person_raise_shake");
                    }
                }
                const auto wrist = pack.bone(pack.player(), "rightitem");
                const auto shown = [&](bool left, bool riptide) {
                    return bow ? hands::FirstPersonBowTransform(pack.used, swing, 0, left, slim, 0, pack.life)
                               : hands::FirstPersonTridentTransform(pack.used, swing, 0, left, slim, riptide,
                                                                    0, pack.life);
                };
                const auto expected = bow ? hung(wrist, item.at("rightitem"), {}, false)
                                          : hung(wrist, item.at("pole"), {0, 24, 0}, true);
                ASSERT_LT(gap(shown(false, false), expected, 16), 16 * exact) << pack.mainItem << step;
                ASSERT_LT(gap(shown(true, false), grow({-1, 1, 1}) * expected, 16), 16 * exact) << step;
                if (!bow) {
                    pack.play(item, "trident.wield_first_person_riptide");
                    ASSERT_LT(gap(shown(false, true), hung(wrist, item.at("pole"), {0, 24, 0}, true), 16),
                              16 * exact);
                }
            }
        }
    }

    TEST_P(FirstPersonPack, Crossbow) {
        Pack pack(slim);
        pack.mainItem = "crossbow";
        pack.maxUse = 25;
        for (int step = -20; step < 500; ++step) {
            pack.used = step <= 0 ? -1 : step / 20.0f;
            pack.life = 3 + step / 400.0f;
            const float swing = step < 100 ? (step + 20) / 120.0f : 0;
            pack.set("attack_time", swing);
            pack.prepare();
            pack.set("bob_animation", 0);
            const double shortArm = slim ? 0.5 : 0;
            pack.set("short_arm_offset_right", 0);
            pack.run(Pack::root() / "attachables/crossbow.entity.json", "minecraft:attachable",
                     "pre_animation");
            const auto pose = pack.player();
            attachable::Pose item;
            pack.play(item, "crossbow.wield");
            if (pack.used >= 0) {
                pack.play(item, "crossbow.wield_first_person_pull");
            }
            const auto expected = hung(pack.bone(pose, "rightitem"), item.at("rightitem"), {}, true);
            for (const bool left : {false, true}) {
                const auto shown =
                    hands::FirstPersonCrossbowPose({}, pack.used, swing, 0, left, slim, 0, pack.life);
                ASSERT_LT(gap(shown.item, left ? grow({-1, 1, 1}) * expected : expected, 16), 16 * exact)
                    << step;
                ASSERT_EQ(shown.supportArm.has_value(), pack.used > 0);
                if (shown.supportArm) {
                    auto arm = pack.bone(pose, "leftarm") * meshUp;
                    arm = move({0, -shortArm * modelPixel, 0}) * arm;
                    ASSERT_LT(gap(*shown.supportArm, left ? mirrored(arm) : arm, 12), 12 * exact) << step;
                }
            }
        }
    }

    TEST_P(FirstPersonPack, Shield) {
        for (const bool main : {true, false}) {
            for (const bool bow : {false, true}) {
                Pack pack(slim);
                pack.offhand = !main;
                (main ? pack.mainItem : pack.offItem) = "shield";
                const auto script = Pack::root() / "attachables/shield.entity.json";
                pack.run(script, "minecraft:attachable", "initialize");
                pack.set("bob_animation", 0);
                pack.set("short_arm_offset_right", 0);
                pack.set("is_using_bow", bow);
                for (int step = -20; step <= 100; ++step) {
                    const float ticks = step < 0 ? -1 : step / 20.0f;
                    pack.blocking = step >= 0;
                    pack.offhandHeight = 0.6f;
                    pack.set("player_arm_height", 0.6);
                    attachable::Pose item;
                    const std::string name =
                        std::string("shield.wield_") + (main ? "main" : "off") + "_hand_first_person";
                    pack.play(item, (name + (pack.blocking ? "_blocking" : "")).c_str(),
                              std::min(std::max(ticks, 0.0f) / 20, 0.1f));
                    const auto hand = pack.bone(pack.player(), main ? "rightitem" : "leftitem");
                    const auto expected = hung(hand, item.at("shield"), {1, 15.5f, 3}, true);
                    const auto equip =
                        hands::FirstPersonSwapOffsets(glm::vec2(0.4f), main ? "minecraft:shield" : "",
                                                      main ? "" : "minecraft:shield", pack.blocking, false);
                    const auto shown = hands::FirstPersonShieldTransform(
                        main, !main, slim, 0, main ? equip.x : equip.y, ticks, bow && !main, 0);
                    ASSERT_LT(gap(shown, expected, 16), 16 * exact) << main << bow << step;
                }
            }
        }
    }

    TEST_P(FirstPersonPack, SpyglassAndSpear) {
        Pack glass(slim);
        glass.mainItem = "spyglass";
        glass.set("bob_animation", 0);
        glass.set("short_arm_offset_right", 0);
        attachable::Pose held;
        glass.play(held, "spyglass.holding");
        ASSERT_LT(gap(hands::FirstPersonSpyglassTransform(0, 0, false, slim, 0),
                      hung(glass.bone(glass.player(), "rightitem"), held.at("spyglass"), {}, true), 16),
                  16 * exact);

        for (const auto& [name, item] : items::kItems) {
            if (!item.spear) {
                continue;
            }
            Pack pack(slim);
            pack.spear = item.spear;
            const auto expected = [&](bool use, bool attack) {
                attachable::BoneXform spear;
                spear.position = {0, 24, -27};
                spear.rotation.z =
                    static_cast<float>(-20 + pack.get("fp_melee_spear_use_attachable_rotation_z") +
                                       pack.get("fp_melee_spear_attack_attachable_rotation_z"));
                return hung(pack.bone(pack.player(use, attack), "rightitem"), spear, {}, true);
            };
            const auto shown = [&](float attack, float use, bool cut = false) {
                return hands::FirstPersonSpearTransform(
                    hands::FirstPersonSpearMotion(*item.spear, attack, use, cut), 0, false, slim, 0, 0);
            };
            for (int step = 0; step <= 400; ++step) {
                const float swing = step < 400 ? step / 400.0f : 0;
                pack.set("attack_time", swing);
                pack.prepare();
                pack.set("bob_animation", 0);
                pack.set("short_arm_offset_right", 0);
                ASSERT_LT(gap(shown(swing, -1), expected(false, swing > 0), 16), 16 * exact) << name << step;
            }
            pack.set("attack_time", 0);
            for (int step = 1; step <= 400 * 4; ++step) {
                pack.used = step / 4.0f;
                pack.prepare();
                // The game overshoots more in the middle of `ease_in_out_back` than the engine of the packs.
                const double x = 2 * std::min(pack.used / static_cast<float>(item.spear->raiseTicks), 1.0f);
                const auto back = [](double u, double over) {
                    return u * u * ((over + 1) * u - over) / 2;
                };
                const auto raised = [&](double over) {
                    return x < 1 ? back(x, over) : 1 - back(2 - x, over);
                };
                pack.set("fp_melee_spear_use_item_rotation_z",
                         pack.get("fp_melee_spear_use_item_rotation_z") -
                             60 * (raised(1.70158 * 1.525) - raised(1.70158)));
                ASSERT_LT(gap(shown(0, pack.used), expected(true, false), 16), 32 * exact) << name << step;
            }
        }
    }

    // --- What the game computes itself.

    const glm::mat4 spriteInHand = turn(45, Y) * grow(glm::vec3(0.4f)) * grow(glm::vec3(1.5f)) * turn(50, Y) *
                                   turn(335, Z) * move({0.075f, -0.245f, -0.1f}) *
                                   grow(glm::vec3(1 / 16.0f)) * turn(90, Z) * turn(-90, X) * turn(-90, Y) *
                                   move({0, 0, -16});

    // A pixel of the sprite, counted from its top left corner, on the middle of its thickness.
    glm::vec3 pixelOf(const glm::mat4& hand, float x, float y) {
        return hand * glm::vec4(x, 0.5f, y, 1);
    }
    glm::vec3 pointOf(const glm::mat4& shown, float x, float y) {
        return shown * glm::vec4(x / 16, 1 - y / 16, 0.5f, 1);
    }

    TEST(FirstPersonHand, SpritesLieAsInTheGame) {
        const auto same = [](const glm::mat4& shown, const glm::mat4& game, const char* what, float step) {
            for (const float x : {0.0f, 16.0f}) {
                for (const float y : {0.0f, 16.0f}) {
                    ASSERT_LT(glm::length(pointOf(shown, x, y) - pixelOf(game, x, y)), 0.0005f)
                        << what << step;
                }
            }
        };
        const glm::mat4 rod = turn(45, Y) * grow(glm::vec3(0.4f)) * turn(180, Y) * grow(glm::vec3(2.5f)) *
                              turn(-45, Y) * spriteInHand;
        for (int step = 0; step <= 320; ++step) {
            const float t = step < 320 ? step / 320.0f : 0, equip = step / 320.0f;
            const float root = std::sqrt(t) * pi;
            const auto rest = move({0.56f, -0.52f, -0.72f}) * move({0, -0.6f * equip, 0});
            const auto swing =
                move({-0.4f * std::sin(root), 0.2f * std::sin(2 * root), -0.2f * std::sin(t * pi)});
            const auto item = swing * rest * turn(45, Y) * turn(-20 * std::sin(t * t * pi), Y) *
                              turn(-20 * std::sin(root), Z) * turn(-80 * std::sin(root), X) * turn(-45, Y);
            const auto hand = hands::ItemTransform(t, equip, false);
            same(hand * hands::SpriteGrip(false), item * spriteInHand, "sprite", t);
            same(hand * hands::SpriteGrip(true), item * rod, "rod", t);
            same(hands::FirstPersonGoatHornTransform(equip, false),
                 turn(25, Y) * turn(32.742f, X) * turn(1.2f, Z) * move({-0.405f, 0.023f, 0.344f}) * rest *
                     spriteInHand,
                 "horn", t);
            const float used = step / 8.0f;
            same(hands::FirstPersonBrushTransform(used, 0.5f, equip, false),
                 move({0.28f, 0.196f, -0.184f}) * turn(-80, X) * turn(90, Y) *
                     turn(75 * std::cos(used * pi / 5) - 15, X) * move({0, 0.452f, 0.608f}) * rest *
                     spriteInHand,
                 "brush", used);
            same(hands::FirstPersonBrushTransform(-1, t, equip, false), item * spriteInHand, "brush at rest",
                 t);
            const float eaten = step / 10.0f, left = 1 - eaten / 32, ease = 1 - std::pow(left, 27.0f);
            const float bite = left < 0.8f ? std::abs(std::cos((32 - eaten) / 4 * pi)) * 0.1f : 0;
            same(hands::FirstPersonConsumeTransform(eaten, 32, equip, 16.0f / 9, false) *
                     hands::SpriteGrip(false),
                 move({0, bite, 0}) * move({0.55f * ease, -0.5f * ease, 0}) * turn(90 * ease, Y) *
                     turn(10 * ease, X) * turn(30 * ease, Z) * rest * spriteInHand,
                 "eating", eaten);
        }
    }

    TEST(FirstPersonHand, SpritesInTheOffHandLieAsInTheGame) {
        const auto pixels = grow(glm::vec3(1 / 16.0f));
        const auto flat = turn(90, X) * move({-1.25f, -1.125f, 0}) * turn(-80, Z) * turn(-20, Y) *
                          move({-0.3125f, 0.25f, -0.03125f}) * pixels;
        const auto tool =
            move({-0.6875f, -0.125f, -1.53125f}) * turn(-10, Y) * turn(70, X) * turn(80, Z) * pixels;
        // The game has the same place in the numbers for items of packs, rounded.
        const auto packed = move({-1.053f, 0.136f, -0.803f}) * turn(-64.494f, Z) * turn(67.731f, Y) *
                            turn(27.273f, X) * grow({0.063f, 0.063f, 0.062f});
        const auto hand = hands::ItemTransform(0, 0, true);
        for (const float x : {0.0f, 16.0f}) {
            for (const float y : {0.0f, 16.0f}) {
                const auto at = pointOf(hand * hands::OffhandSpriteGrip(false), x, y);
                EXPECT_LT(glm::length(at - pixelOf(flat, x, y)), 0.0005f) << x << " " << y;
                EXPECT_LT(glm::length(at - pixelOf(packed, x, y)), 0.015f) << x << " " << y;
                EXPECT_LT(
                    glm::length(pointOf(hand * hands::OffhandSpriteGrip(true), x, y) - pixelOf(tool, x, y)),
                    0.0005f)
                    << x << " " << y;
            }
        }
    }

    TEST(FirstPersonHand, BrushStrokesHaveNoSteps) {
        glm::mat4 last = hands::FirstPersonBrushTransform(0, 0, 0, false);
        for (int step = 1; step <= 240 * 5; ++step) {
            const auto next = hands::FirstPersonBrushTransform(step / 12.0f, 0, 0, false);
            ASSERT_LT(gap(last, next), 0.12f) << step;
            last = next;
        }
    }

    TEST(FirstPersonHand, MapPaperTurnsWithTheSwing) {
        for (int step = 0; step <= 300; ++step) {
            const float t = step < 300 ? step / 300.0f : 0, root = std::sqrt(t) * pi, pitch = step - 150.0f;
            const float level = std::clamp(1 - pitch / 45 + 0.1f, 0.0f, 1.0f);
            const float tilt = 0.5f - 0.5f * std::cos(level * pi);
            // The game draws 128 pixels downwards, turned twice around.
            const auto paper = turn(90, Y) * turn(180, Z);
            const auto both =
                move({-0.4f * std::sin(root), 0.2f * std::sin(2 * root), -0.2f * std::sin(t * pi)}) *
                move({0, 0.04f - 1.2f * 0.25f - 0.5f * tilt, -0.72f}) * turn(90, Y) * turn(-85 * tilt, Z) *
                turn(-20 * std::sin(t * t * pi), Y) * turn(-20 * std::sin(root), Z) *
                turn(-80 * std::sin(root), X) * grow(glm::vec3(0.38f)) * paper * move({-1, -1, 0}) *
                grow(glm::vec3(2));
            const auto one = move({0, 0.2f * std::sin(2 * root), -0.2f * std::sin(t * pi)}) *
                             move({0, 0.04f - 1.2f * 0.25f, -0.72f}) * turn(90, Y) * grow(glm::vec3(0.38f)) *
                             paper * move({0.85f, 0, -0.25f});
            for (const bool twoHands : {true, false}) {
                const auto shown = hands::FirstPersonMapPose(pitch, t, 0.25f, twoHands, false, false).paper;
                const auto game = twoHands ? both : one;
                for (const glm::vec2 at : {glm::vec2(0, 0), glm::vec2(1, 0), glm::vec2(0, 1)}) {
                    const glm::vec4 p = shown * glm::vec4(at.x - 0.5f, 0.5f - at.y, 0, 1);
                    ASSERT_LT(glm::length(p - game * glm::vec4(at, 0, 1)), 0.001f) << twoHands << step;
                }
            }
        }
    }

    TEST(FirstPersonHand, ViewFollowsTheSteps) {
        for (int step = 0; step <= 480; ++step) {
            const float distance = step / 100.0f, amount = 0.1f * step / 480;
            const float phase = distance * -pi;
            const auto game =
                move({std::sin(phase) * amount * 0.65f, -std::abs(std::cos(phase) * amount), 0}) *
                turn(std::sin(phase) * amount * 3, Z) *
                turn(std::abs(std::cos(phase - 0.2f) * amount) * 5, X);
            ASSERT_LT(gap(hands::HandView(distance, amount), game), 0.0001f) << step;
            ASSERT_LT(gap(hands::HandView(distance + 6000, amount), game), 0.0005f) << step;
        }
    }

    // The spring as the game steps it, for one axis at sixty frames per second.
    struct GameSway {
        float last = 0, speed = 0, offset = 0, velocity = 0;
        void frame(float look) {
            const float seconds = 1 / 60.0f;
            speed = std::clamp(speed * 0.8f + (look - last) / seconds * 0.2f, -50.0f, 50.0f);
            last = look;
            for (int half = 0; half < 2; ++half) {
                velocity += (-900 * offset - 42 * velocity + 90 * speed) / 120;
                offset += velocity / 120;
            }
        }
    };

    float lookAt(float seconds) {
        if (seconds < 0.5f) {
            return 0;
        }
        if (seconds < 1) {
            return (seconds - 0.5f) * 300;
        }
        return 150 - std::min(seconds - 1, 1.0f) * 40;
    }

    float yawOf(const hand::TurnSway& sway) {
        const glm::mat4 view = sway.view();
        return glm::degrees(std::atan2(view[2].x, view[0].x));
    }

    TEST(FirstPersonHand, SwayIsTheSpringOfTheGame) {
        hand::TurnSway sway;
        GameSway game;
        float most = 0;
        for (int frame = 0; frame < 240; ++frame) {
            const float look = lookAt(frame / 60.0f);
            sway.turn({0, look}, 1 / 60.0f);
            game.frame(look);
            ASSERT_NEAR(yawOf(sway), game.offset, 0.02f) << frame;
            most = std::max(most, std::abs(game.offset));
        }
        EXPECT_GT(most, 4) << "a quick turn leaves the hand well behind";
        EXPECT_NEAR(yawOf(sway), 0, 0.001f) << "and it comes back";
    }

    TEST(FirstPersonHand, SwayIsSmoothAtEveryFrameRate) {
        for (const float rate : {24.0f, 30.0f, 60.0f, 144.0f, 240.0f, 1000.0f}) {
            hand::TurnSway sway;
            GameSway game;
            float seconds = 0, last = 0, worst = 0;
            int frames = 0;
            for (int i = 0; seconds < 3; ++i) {
                const float step = (i % 5 == 0 ? 1.6f : 0.85f) / rate;
                seconds += step;
                sway.turn({0, 170 + lookAt(seconds) > 180 ? lookAt(seconds) - 190 : 170 + lookAt(seconds)},
                          step);
                for (; frames <= static_cast<int>(seconds * 60); ++frames) {
                    game.frame(lookAt(frames / 60.0f));
                }
                const float now = yawOf(sway);
                ASSERT_TRUE(std::isfinite(now));
                ASSERT_LT(std::abs(now - last), 5.0f * step * 32) << rate << " at " << seconds;
                worst = std::max(worst, std::abs(now - game.offset));
                last = now;
            }
            EXPECT_LT(worst, rate < 60 ? 2.6f : 1.3f) << rate;
        }
    }

    TEST(FirstPersonHand, SwayStopsWithThePausedGame) {
        hand::TurnSway sway;
        sway.turn({0, 0}, 0.01f);
        for (int i = 1; i < 20; ++i) {
            sway.turn({0, i * 3.0f}, 0.01f);
        }
        const auto held = sway.view();
        for (int i = 0; i < 10; ++i) {
            sway.turn({0, 57}, 0);
        }
        EXPECT_EQ(sway.view(), held);
        sway.turn({40, 57}, 30);
        EXPECT_LT(gap(sway.view(), glm::mat4(1)), 0.13f) << "a long absence is one short step";
    }

    TEST(FirstPersonHand, InterruptedJabFadesIntoTheRaisedSpear) {
        const auto& timing = items::kIronSpear;
        for (const float cutAt : {0.02f, 0.1f, 0.15f, 0.4f, 0.8f}) {
            const auto at = [&](float ticks) {
                const float swing = cutAt + ticks / timing.swingTicks;
                const auto motion =
                    hands::FirstPersonSpearMotion(timing, swing < 1 ? swing : 0, ticks, ticks >= 0);
                return hands::FirstPersonSpearTransform(motion, 0, false, false, 0, 0);
            };
            auto last = at(-1 / 12.0f);
            const float jab = 2.6f;
            for (int step = 0; step <= 240; ++step) {
                const auto next = at(step / 12.0f);
                ASSERT_LT(gap(last, next, 16), jab) << cutAt << " " << step;
                last = next;
            }
        }
    }

    TEST(FirstPersonHand, EatingRunsEvenlyWhenTheUseIsCountedByAnotherClock) {
        HandRenderer renderer;
        hand::TickIn in;
        in.main.name = "minecraft:bread";
        in.main.count = 1;
        in.usePressed = true;
        // The movement counts the use. Its ticks fall before or after the ones of the hand.
        const int counted[]{0, 1, 1, 3, 4, 4, 6, 7, 8, 8, 10};
        float last = 0;
        for (const int ticks : counted) {
            in.useTicks = ticks;
            renderer.Tick(in, {});
            for (int frame = 0; frame < 12; ++frame) {
                const float now = renderer.ConsumeTicks(frame / 12.0f);
                ASSERT_LE(std::abs(now - last), 1.01f / 12) << ticks << " " << frame;
                last = now;
            }
        }
        in.useTicks = 0;
        renderer.Tick(in, {});
        EXPECT_EQ(renderer.ConsumeTicks(0), 0) << "the next bread starts over";
        in.useTicks = -1;
        renderer.Tick(in, {});
        EXPECT_LT(renderer.ConsumeTicks(0.5f), 0);
    }

    TEST(FirstPersonHand, StepsStayEvenOnALongWalk) {
        WalkBob bob;
        float last = 0, moved = 0;
        for (int tick = 0; tick < 200000; ++tick) {
            bob.Tick(0.2158, 0.118, true, false, 0, false);
            for (const float partial : {0.0f, 0.5f, 1.0f}) {
                const float angle = pi * bob.BedrockDistance(partial);
                const float now = std::atan2(std::sin(angle), std::cos(angle));
                const float step = std::remainder(now - last, 2 * pi);
                last = now;
                moved = std::max(moved, std::abs(step));
                ASSERT_NEAR(step,
                            tick == 0 && partial == 0 ? step
                            : partial == 0            ? 0
                                                      : 0.2158f * 0.3f * pi,
                            0.004f)
                    << tick << " " << partial;
            }
        }
        EXPECT_LT(bob.bedrockDist, 1100);
        bob.Tick(0.2158, 0.118, false, false, 0.4, false);
        EXPECT_EQ(bob.bedrockSpeed, 0) << "the arm rests in the air";
    }

    TEST(FirstPersonHand, SwapOffsetsWithTwoHands) {
        const glm::vec2 swap(0.6f, 0.4f);
        const auto offsets = [&](const char* main, const char* off, bool blocking) {
            return hands::FirstPersonSwapOffsets(swap, main, off, blocking, true);
        };
        EXPECT_EQ(offsets("minecraft:bow", "minecraft:shield", false), swap)
            << "the shield drops like any item";
        EXPECT_EQ(offsets("minecraft:bow", "minecraft:filled_map", false), glm::vec2(0.6f, 0));
        EXPECT_EQ(offsets("minecraft:bow", "minecraft:shield", true), glm::vec2(0, 0.4f));
        EXPECT_EQ(offsets("minecraft:shield", "minecraft:shield", true), swap);
    }
}
