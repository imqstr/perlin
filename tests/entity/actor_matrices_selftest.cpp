#include "client/systems/attachable/Animation.hpp"
#include "client/systems/attachable/Geometry.hpp"
#include "client/systems/entity/BedrockAnimation.hpp"
#include "client/systems/entity/EntityTraits.hpp"
#include "client/systems/entity/JavaAnimation.hpp"
#include "util/FileIo.hpp"

#include "../support/TestData.hpp"
#include <gtest/gtest.h>

#include <cmath>
#include <glm/gtc/matrix_transform.hpp>
#include <random>
#include <string>
#include <vector>

using namespace perlin;
using namespace perlin::attachable;

namespace {
    struct Root {
        glm::dvec3 position{0.0};
        double yaw = 0, fall = 0, scale = 1;
    };

    glm::dmat4 turn(double degrees, const glm::dvec3& axis) {
        return glm::rotate(glm::dmat4(1), glm::radians(degrees), axis);
    }

    // The original works in pixels with y pointing down from 24 pixels above the feet, half turned around.
    glm::dmat4 originalRoot(const Root& root) {
        glm::dmat4 m = glm::translate(glm::dmat4(1), root.position);
        m = m * turn(std::remainder(180 - root.yaw, 360), {0, 1, 0}) * turn(root.fall, {0, 0, 1});
        m = glm::scale(m, glm::dvec3(-1, -1, 1) * root.scale);
        m = glm::translate(m, glm::dvec3(0, -24.0 / 16 - 1.0 / 128, 0));
        return glm::scale(m, glm::dvec3(1.0 / 16));
    }

    std::vector<glm::dmat4> originalBones(const Geometry& geometry, const Pose& pose) {
        std::vector<glm::dmat4> bones;
        for (const Bone& bone : geometry.bones) {
            const auto found = pose.find(bone.name);
            const BoneXform x = found == pose.end() ? BoneXform{} : found->second;
            const glm::vec3 origin =
                bone.parent < 0 ? glm::vec3(0, 24, 0) : geometry.bones[bone.parent].pivot;
            const glm::dvec3 offset(bone.pivot - origin + x.position);
            const glm::dvec3 angles(bone.rotation + x.rotation);
            glm::dmat4 m = bone.parent < 0 ? glm::dmat4(1) : bones[bone.parent];
            m = glm::translate(m, glm::dvec3(offset.x, -offset.y, offset.z));
            if (x.entityRelativeRotation)
                m = glm::translate(glm::dmat4(1), glm::dvec3(m[3]));
            m = m * turn(angles.z, {0, 0, 1}) * turn(angles.y, {0, 1, 0}) * turn(angles.x, {1, 0, 0});
            bones.push_back(glm::scale(m, glm::dvec3(x.scale)));
        }
        return bones;
    }

    glm::mat4 drawnRoot(const Root& root, const std::string& type, double deathTime) {
        glm::mat4 m = glm::translate(glm::mat4(1), glm::vec3(root.position));
        m = glm::rotate(m, glm::radians(static_cast<float>(-root.yaw)), glm::vec3(0, 1, 0));
        m = glm::scale(m, glm::vec3(1, 1, -1));
        m = glm::rotate(m,
                        glm::radians(-entity::TraitsOf(type).bedrockDeathFall *
                                     entity::java::Fallen(static_cast<float>(deathTime))),
                        glm::vec3(0, 0, 1));
        m = glm::scale(m, glm::vec3(static_cast<float>(root.scale) / 16));
        return glm::translate(m, glm::vec3(0, entity::bedrock::kModelLift, 0));
    }

    void expectSame(const Geometry& geometry, const Pose& pose, const Root& root = {},
                    const std::string& type = "minecraft:cow", double deathTime = 0) {
        const glm::dmat4 original = originalRoot(root);
        const glm::mat4 drawn = drawnRoot(root, type, deathTime);
        const auto reference = originalBones(geometry, pose);
        std::vector<glm::mat4> bones;
        ComputeBoneMatrices(geometry, pose, nullptr, nullptr, bones);
        ASSERT_EQ(bones.size(), reference.size());
        for (size_t i = 0; i < bones.size(); ++i)
            for (const glm::dvec3 offset : {glm::dvec3(0), {8, 0, 0}, {0, 8, 0}, {0, 0, 8}}) {
                const glm::dvec4 local(offset.x, -offset.y, offset.z, 1);
                const glm::vec4 model(geometry.bones[i].pivot + glm::vec3(offset), 1);
                const glm::dvec3 difference(original * reference[i] * local -
                                            glm::dvec4(drawn * bones[i] * model));
                ASSERT_LT(glm::length(difference), 2e-4) << geometry.id << " " << geometry.bones[i].name;
            }
    }

    const Geometry& rig() {
        static const GeometryLibrary library = [] {
            GeometryLibrary loaded;
            loaded.Load(R"({"format_version":"1.12.0","minecraft:geometry":[{
                "description":{"identifier":"geometry.rig","texture_width":64,"texture_height":32},"bones":[
                {"name":"body","pivot":[1,18,3],"rotation":[20,-15,10]},
                {"name":"arm","parent":"body","pivot":[-5,22,0],"rotation":[0,30,0]},
                {"name":"hand","parent":"arm","pivot":[-6,12,1]},
                {"name":"head","parent":"body","pivot":[0,24,-2]}]}]})");
            return loaded;
        }();
        return *library.Find("geometry.rig");
    }
}

TEST(ActorMatrices, FeetStandJustAboveTheGround) {
    const glm::vec4 feet = drawnRoot({{10, 64, -5}, 0, 0, 1}, "minecraft:creeper", 0) * glm::vec4(0, 0, 0, 1);
    const glm::vec4 face =
        drawnRoot({{10, 64, -5}, 90, 0, 1}, "minecraft:creeper", 0) * glm::vec4(-4, 18, -4, 1);
    EXPECT_LT(glm::length(glm::vec3(feet) - glm::vec3(10, 64.0078125f, -5)), 1e-5f);
    EXPECT_LT(glm::length(glm::vec3(face) - glm::vec3(9.75f, 65.1328125f, -5.25f)), 1e-5f);
}

TEST(ActorMatrices, BonesFollowTheOriginal) {
    std::mt19937 random(7);
    const auto number = [&](float limit) {
        return std::uniform_real_distribution<float>(-limit, limit)(random);
    };
    expectSame(rig(), {});
    for (int i = 0; i < 2000; ++i) {
        Pose pose;
        for (const Bone& bone : rig().bones) {
            BoneXform& x = pose[bone.name];
            x.rotation = {number(180), number(180), number(180)};
            x.position = {number(6), number(6), number(6)};
            x.scale = 1.0f + glm::vec3(number(0.6f), number(0.6f), number(0.6f));
            x.entityRelativeRotation = i % 3 == 0 && (bone.name == "head" || bone.name == "arm");
        }
        expectSame(rig(), pose, {{number(20), number(20), number(20)}, number(720), 0, 1 + number(0.5f)});
    }
}

TEST(ActorMatrices, CorpsesFallToTheirLeft) {
    for (const std::string type : {"minecraft:cow", "minecraft:spider", "minecraft:cave_spider"})
        for (int i = 0; i <= 240; ++i) {
            const double time = i / 240.0;
            const double fallen = std::min(1.0, std::sqrt(std::max(0.0, (time * 20 - 1) / 20 * 1.6)));
            const double fall = time > 0 ? fallen * (type == "minecraft:spider" ? 180 : 90) : 0;
            expectSame(rig(), {}, {{1, 2, 3}, i * 1.5, fall, 1}, type, time);
        }
    EXPECT_GT((drawnRoot({}, "minecraft:cow", 1) * glm::vec4(0, 16, 0, 1)).x, 0.9f);
}

TEST(ActorMatrices, VanillaMobsStandTurnAndWalk) {
    const std::string root = test::vanillaPack();
    if (root.empty())
        GTEST_SKIP() << "set PERLIN_VANILLA_PACK to the extracted vanilla resource pack";
    struct Walk : molang::Host {
        double distance = 0;
        bool Query(const std::string& name, const molang::Args&, molang::Value& out) override {
            out = molang::Value::Num(name == "modified_distance_moved" ? distance
                                     : name == "target_x_rotation"     ? 25
                                     : name == "target_y_rotation"     ? -40
                                                                       : 1);
            return true;
        }
    };
    const struct {
        const char *models, *geometry, *animations;
        std::vector<const char*> clips;
    } mobs[] = {
        {"cow.v2", "geometry.cow.v2", "quadruped", {"animation.quadruped.walk"}},
        {"zombie", "geometry.zombie.v1.8", "humanoid", {"animation.humanoid.move"}},
        {"creeper", "geometry.creeper.v1.8", "creeper", {"animation.creeper.legs"}},
    };
    for (const auto& mob : mobs) {
        GeometryLibrary models;
        models.Load(file::Read(root + "/models/mobs.json"));
        models.Load(file::Read(root + "/models/entity/" + mob.models + ".geo.json"));
        const Geometry* geometry = models.Find(mob.geometry);
        ASSERT_TRUE(geometry) << mob.geometry;
        ASSERT_GE(geometry->bones.size(), 5) << mob.geometry;
        expectSame(*geometry, {});
        for (const Bone& bone : geometry->bones)
            for (int step = -180; step <= 180; step += 15) {
                Pose pose;
                pose[bone.name].rotation = {step, step * 0.5f, -step * 0.25f};
                expectSame(*geometry, pose, {{4, 5, 6}, step * 2.0, 0, 1});
            }
        AnimationLibrary library;
        library.LoadAnimations(file::Read(root + "/animations/" + mob.animations + ".animation.json"));
        library.LoadAnimations(file::Read(root + "/animations/look_at_target.animation.json"));
        Walk host;
        molang::Scope scope;
        scope.host = &host;
        for (int i = 0; i < 480; ++i) {
            host.distance = i / 24.0;
            scope.variables["tcos0"] = molang::Value::Num(40 * std::cos(host.distance * 0.6662));
            Pose pose;
            for (const char* clip : mob.clips) {
                ASSERT_TRUE(library.Find(clip)) << clip;
                Apply(*library.Find(clip), scope, 0, 1, pose, RestRotationLookup(geometry),
                      DefaultTranslationLookup(geometry));
            }
            ASSERT_FALSE(pose.empty());
            expectSame(*geometry, pose, {{i / 240.0, 0, 0}, i * 0.75, 0, 1});
        }
    }
}
