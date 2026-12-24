#include "client/systems/entity/BedrockAnimation.hpp"
#include "client/systems/attachable/Geometry.hpp"
#include "../support/TestData.hpp"
#include "../support/VanillaPlayer.hpp"

#include <glm/gtc/matrix_transform.hpp>
#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <optional>
#include <string>
#include <vector>

using namespace perlin::entity;
using perlin::attachable::BoneXform;
using perlin::attachable::Pose;

namespace {
    struct Situation {
        const char* name;
        uint64_t flags = 0;
        float swimAmount = 0;
        float attack = 0;
        float speed = 0;
    };

    constexpr Situation situations[]{
        {"standing"},
        {.name = "walking", .speed = 0.8f},
        {.name = "sneaking", .flags = flag::Sneaking, .speed = 0.3f},
        {.name = "riding", .flags = flag::Riding},
        {.name = "gliding", .flags = flag::Gliding},
        {.name = "swimming", .flags = flag::Swimming, .swimAmount = 1},
        {.name = "leaving the water", .swimAmount = 0.4f},
        {.name = "attacking", .attack = 0.35f},
        {.name = "attacking while sneaking", .flags = flag::Sneaking, .attack = 0.7f},
        {.name = "attacking while swimming", .flags = flag::Swimming, .swimAmount = 1, .attack = 0.35f},
        {.name = "attacking while riding", .flags = flag::Riding, .attack = 0.1f},
    };

    class PlayerItemPose : public testing::Test {
    protected:
        void SetUp() override {
            const std::string pack = perlin::test::vanillaPack();
            if (pack.empty()) {
                GTEST_SKIP() << "set PERLIN_VANILLA_PACK to the extracted vanilla resource pack";
            }
            vanilla.emplace(pack);
            player.isPlayer = true;
            context.e = &player;
            // The spear's clip runs one tick behind its use counter, which this cancels.
            context.partial = 1;
        }

        void use(float ticks, float duration) {
            context.using_ = ticks >= 0;
            context.usedTicks = std::max(ticks, 0.0f);
            context.maxUseTicks = duration;
        }

        // What the game sets in code from the item in use, once per tick.
        std::vector<std::pair<std::string_view, double>> variables(float attack) const {
            const bool used = context.using_;
            const auto uses = [&](std::string_view item) {
                return used && player.mainHand == item;
            };
            const int tick = static_cast<int>(context.usedTicks);
            const int grace = static_cast<int>(context.maxUseTicks) - 24;
            return {
                {"attack_time", attack},
                {"is_sneaking", player.Has(flag::Sneaking)},
                {"is_brandishing_spear", uses("minecraft:trident")},
                {"charge_amount", uses("minecraft:trident") ? std::min(tick / 10.0, 1.0) : 0},
                {"is_holding_spyglass", uses("minecraft:spyglass")},
                {"is_tooting_goat_horn", uses("minecraft:goat_horn")},
                {"is_using_brush", uses("minecraft:brush")},
                {"damage_nearby_mobs", player.Has(flag::SpinAttack) && !player.Has(flag::Gliding)},
                {"use_item_startup_progress", !used           ? 0
                                              : tick >= grace ? 1
                                                              : double(tick) / grace},
                {"use_item_interval_progress", used && tick > grace ? 0.25 * ((tick - grace) & 3) : 0},
            };
        }

        void compare(const std::string& what, float attack = 0) {
            const Pose expected = vanilla->pose(context, variables(attack));
            std::array<bedrock::SpearAttachmentMotion, 2> spears;
            Pose actual = bedrock::PlayerPose(context, attack, false, false, &spears);
            bedrock::HoldCrossbow(actual, context, false);
            for (const char* bone : {"rightarm", "leftarm", "body", "rightitem", "leftitem"}) {
                const auto find = [&](const Pose& pose) {
                    const auto found = pose.find(bone);
                    return found == pose.end() ? BoneXform{} : found->second;
                };
                const BoneXform want = find(expected), have = find(actual);
                const auto turn =
                    perlin::attachable::EulerZYX(want.rotation) - perlin::attachable::EulerZYX(have.rotation);
                for (int axis = 0; axis < 3; ++axis) {
                    ASSERT_LT(glm::length(turn[axis]), 0.0005f)
                        << what << ": " << bone << " turns to " << have.rotation.x << ", " << have.rotation.y
                        << ", " << have.rotation.z << " instead of " << want.rotation.x << ", "
                        << want.rotation.y << ", " << want.rotation.z;
                    ASSERT_NEAR(have.position[axis], want.position[axis], 0.0005f) << what << ": " << bone;
                }
            }
        }

        // From the tick before the use to its last tick, in every situation.
        void compareUse(int lastTick, float duration) {
            for (const auto& situation : situations) {
                player.flags = situation.flags | actorFlags;
                context.swimAmount = situation.swimAmount;
                context.limbAmount = situation.speed;
                context.limbSwing = 4 * situation.speed;
                for (const glm::vec2 look : {glm::vec2(0), glm::vec2(35, -40), glm::vec2(-70, 48)}) {
                    context.pitch = look.x;
                    context.headYaw = look.y;
                    for (int tick = -1; tick <= lastTick; ++tick) {
                        use(static_cast<float>(tick), duration);
                        context.life = 1.7f + static_cast<float>(tick) / 20;
                        compare(std::string(situation.name) + " with " + player.mainHand + ", tick " +
                                    std::to_string(tick),
                                situation.attack);
                        if (HasFatalFailure()) {
                            return;
                        }
                    }
                }
            }
        }

        std::optional<perlin::test::VanillaPlayer> vanilla;
        Entity player;
        QueryContext context;
        uint64_t actorFlags = 0;
    };
}

TEST_F(PlayerItemPose, Swing) {
    context.limbAmount = 0.6f;
    context.limbSwing = 2.1f;
    context.pitch = 20;
    context.headYaw = 30;
    for (const char* item :
         {"", "minecraft:diamond_sword", "minecraft:wooden_spear", "minecraft:netherite_spear"}) {
        player.mainHand = item;
        for (int step = 0; step < 240; ++step) {
            const float attack = static_cast<float>(step) / 240;
            compare("swing " + std::to_string(attack), attack);
            if (HasFatalFailure()) {
                return;
            }
        }
    }
}

TEST_F(PlayerItemPose, PlainItems) {
    player.mainHand = "minecraft:stick";
    player.offHand = "minecraft:torch";
    compareUse(-1, 0);
}

TEST_F(PlayerItemPose, Food) {
    player.mainHand = "minecraft:apple";
    compareUse(31, 32);
    player.mainHand = "minecraft:honey_bottle";
    compareUse(39, 40);
    player.mainHand = "minecraft:dried_kelp";
    compareUse(15, 16);
}

TEST_F(PlayerItemPose, Bow) {
    player.mainHand = "minecraft:bow";
    compareUse(25, 72000);
}

TEST_F(PlayerItemPose, Crossbow) {
    player.mainHand = "minecraft:crossbow";
    compareUse(24, 25);
    player.mainHandCrossbow.projectile = perlin::CrossbowState::Projectile::Arrow;
    compareUse(-1, 25);
    player.offHand = "minecraft:shield";
    context.blocking = true;
    compareUse(-1, 25);
}

TEST_F(PlayerItemPose, Trident) {
    player.mainHand = "minecraft:trident";
    compareUse(14, 72000);
    actorFlags = flag::SpinAttack;
    compareUse(-1, 72000);
}

TEST_F(PlayerItemPose, Shield) {
    context.blocking = true;
    player.mainHand = "minecraft:shield";
    compareUse(-1, 72000);
    player.mainHand = "minecraft:diamond_sword";
    player.offHand = "minecraft:shield";
    compareUse(-1, 72000);
}

TEST_F(PlayerItemPose, SpyglassAndHorn) {
    player.mainHand = "minecraft:spyglass";
    compareUse(12, 1200);
    player.mainHand = "minecraft:goat_horn";
    compareUse(12, 140);
}

TEST_F(PlayerItemPose, Spear) {
    player.offHand = "minecraft:torch";
    for (const char* spear : {"minecraft:wooden_spear", "minecraft:netherite_spear"}) {
        player.mainHand = spear;
        compareUse(330, 72000);
    }
}

namespace {
    struct ItemSlot final : perlin::molang::Host {
        const char* slot = "main_hand";

        bool Context(const std::string& name, perlin::molang::Value& out) override {
            out = name == "item_slot" ? perlin::molang::Value::Str(slot) : perlin::molang::Value::Num(0);
            return true;
        }
    };
}

TEST(HeldItemModel, SitsWhereThePackPutsIt) {
    const std::string pack = perlin::test::vanillaPack();
    if (pack.empty()) {
        GTEST_SKIP() << "set PERLIN_VANILLA_PACK to the extracted vanilla resource pack";
    }
    struct Case {
        std::string model;
        std::vector<std::string> clips;
        const char* slot;
        glm::mat4 placement;
    };
    const Case cases[]{
        {"trident", {"wield_third_person"}, "main_hand", bedrock::TridentAttachmentTransform(false, false)},
        {"trident",
         {"wield_third_person", "wield_third_person_raise"},
         "main_hand",
         bedrock::TridentAttachmentTransform(true, false)},
        {"shield", {"wield_third_person"}, "main_hand", bedrock::ShieldAttachmentTransform(true, false)},
        {"shield", {"wield_third_person"}, "off_hand", bedrock::ShieldAttachmentTransform(false, true)},
        {"spyglass", {"holding"}, "main_hand", bedrock::SpyglassAttachmentTransform(false, false)},
        {"spyglass", {"scoping"}, "main_hand", bedrock::SpyglassAttachmentTransform(true, false)},
        {"spear", {"held_third_person"}, "main_hand", bedrock::SpearAttachmentTransform(0, 0, false)},
    };
    for (const auto& [model, clips, slot, placement] : cases) {
        perlin::attachable::GeometryLibrary models;
        models.Load(perlin::file::Read(pack + "/models/entity/" + model + ".geo.json"));
        const auto* geometry = models.Find("geometry." + model);
        ASSERT_TRUE(geometry) << model;
        perlin::attachable::AnimationLibrary library;
        library.LoadAnimations(perlin::file::Read(pack + "/animations/" + model + ".animation.json"));
        ItemSlot host;
        host.slot = slot;
        perlin::molang::Scope scope;
        scope.host = &host;
        Pose pose;
        for (const auto& clip : clips) {
            const auto* animation = library.Find("animation." + model + "." + clip);
            ASSERT_TRUE(animation) << model << ": " << clip;
            perlin::attachable::Apply(*animation, scope, 0, 1, pose);
        }
        std::vector<glm::mat4> bones;
        perlin::attachable::ComputeBoneMatrices(*geometry, pose, nullptr, nullptr, bones);
        // A bound model is authored 24 pixels above the bone that carries it.
        const auto want = glm::translate(glm::mat4(1), glm::vec3(0, -24, 0)) * bones.front();
        const auto have = glm::translate(placement, -geometry->bones.front().pivot);
        for (int column = 0; column < 4; ++column) {
            EXPECT_LT(glm::length(want[column] - have[column]), 0.0001f)
                << model << " in the " << slot << ", column " << column << ": " << have[column].x << ", "
                << have[column].y << ", " << have[column].z << " instead of " << want[column].x << ", "
                << want[column].y << ", " << want[column].z;
        }
    }
}
