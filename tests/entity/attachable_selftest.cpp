#include "client/systems/attachable/Animation.hpp"
#include "client/systems/attachable/Attachable.hpp"
#include "client/systems/attachable/Geometry.hpp"
#include "client/systems/actor/Molang.hpp"
#include "client/systems/actor/EntityTracker.hpp"
#include "client/systems/resources/ServerPacks.hpp"
#include "util/FileIo.hpp"

#include "../support/TempDirectory.hpp"
#include "../support/TestData.hpp"
#include <gtest/gtest.h>
#include <algorithm>
#include <cmath>
#include <chrono>
#include <filesystem>
#include <limits>
#include <random>
#include <bit>
#include <span>

using namespace perlin;

namespace {
    double Eval(const std::string& text, molang::Scope& scope) {
        return molang::Expr::Parse(text)->Number(scope);
    }

    std::string Slurp(const std::string& path) {
        const std::string contents = file::Read(path);
        return contents;
    }

    struct TestHost : molang::Host {
        double animTime = 0;
        bool Query(const std::string& name, const molang::Args&, molang::Value& out) override {
            if (name == "anim_time") {
                out = molang::Value::Num(animTime);
                return true;
            }
            if (name == "life_time") {
                out = molang::Value::Num(2.0);
                return true;
            }
            if (name == "use") {
                out = molang::Value::Num(5.0);
                return true;
            }
            return false;
        }
        bool Context(const std::string& name, molang::Value& out) override {
            if (name == "is_first_person") {
                out = molang::Value::Num(1.0);
                return true;
            }
            return false;
        }
    };
}

TEST(Attachable, NativeItemPose) {
    namespace fs = std::filesystem;
    using attachable::ItemPose;
    const auto suffix = std::chrono::steady_clock::now().time_since_epoch().count();
    const fs::path root = fs::temp_directory_path() / ("perlin-attachable-" + std::to_string(suffix));
    EXPECT_TRUE(file::Write(root / "attachables/scope_probe.json", R"({
        "minecraft:attachable": {"description": {
            "identifier": "test:scope_probe",
            "textures": {"default": "rest", "scripted": "scripted", "enchanted": "enchanted"},
            "geometry": {"default": "geometry.scope_probe", "alternate": "geometry.scope_probe.alternate"},
            "animations": {"offset": "animation.scope_probe.offset"},
            "scripts": {
                "initialize": ["v.did_init = 1;"],
                "pre_animation": ["v.did_update = 1;"],
                "animate": ["offset"]
            },
            "render_controllers": ["controller.render.scope_probe"]
        }}
    })"));
    EXPECT_TRUE(file::Write(root / "models/entity/scope_probe.geo.json", R"({
        "format_version": "1.8.0",
        "geometry.scope_probe": {"bones": [{"name": "probe", "cubes": [{"origin": [0, 0, 0], "size": [2, 2, 2], "uv": [0, 0]}]}]},
        "geometry.scope_probe.alternate": {"bones": [{"name": "probe", "cubes": [{"origin": [5, 0, 0], "size": [2, 2, 2], "uv": [0, 0]}]}]}
    })"));
    EXPECT_TRUE(file::Write(root / "animations/scope_probe.animation.json", R"({
        "animations": {"animation.scope_probe.offset": {"loop": true, "bones": {"probe": {"position": [8, 0, 0]}}}}
    })"));
    EXPECT_TRUE(file::Write(root / "render_controllers/scope_probe.render_controllers.json", R"({
        "render_controllers": {"controller.render.scope_probe": {
            "geometry": "q.get_animation_frame == 1 ? Geometry.alternate : Geometry.default",
            "textures": ["v.pass = v.pass + 1; return (v.did_init && v.did_update) || v.pass > 1 ? Texture.scripted : (v.is_enchanted ? Texture.enchanted : Texture.default);"]
        }}
    })"));

    attachable::Attachables attachables([](const std::string&, Texture&) {
        return false;
    });
    attachables.Configure(root.string());
    std::shared_ptr<attachable::Attachables::Instance> instance;
    attachable::ItemState item;
    item.identifier = "test:scope_probe";
    const auto checkPose = [&](ItemPose mode, std::string_view texture, float expectedX) {
        item.pose = mode;
        item.lifeSeconds += 0.05;
        const auto frame = attachables.Evaluate(item, instance);
        EXPECT_TRUE(frame.valid);
        ASSERT_EQ(frame.parts.size(), 1);
        EXPECT_EQ(frame.glint, item.enchanted);
        if (frame.parts.size() == 1) {
            EXPECT_EQ(frame.parts.front().texture, texture);
            float minX = std::numeric_limits<float>::max();
            for (const auto& quad : frame.parts.front().quads)
                for (const auto& point : quad.p)
                    minX = std::min(minX, point.x);
            EXPECT_NEAR(minX, expectedX, 0.001f);
        }
    };
    checkPose(ItemPose::Pack, "scripted", 8);
    checkPose(ItemPose::BindPose, "scripted", 0);
    checkPose(ItemPose::Native, "rest", 0);
    checkPose(ItemPose::Native, "rest", 0);
    item.enchanted = true;
    item.animationFrame = 1;
    checkPose(ItemPose::Native, "enchanted", 5);
    checkPose(ItemPose::Pack, "scripted", 13);
    fs::remove_all(root);
}

TEST(Attachable, MountedLayers) {
    namespace fs = std::filesystem;
    const auto suffix = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto root = fs::temp_directory_path() / ("perlin-layers-" + std::to_string(suffix));
    EXPECT_TRUE(file::Write(root / "attachables/subfolder/custom.json", R"json({
        "minecraft:attachable": {"description": {
            "identifier": "test:blade",
            "textures": {"red": "first", "green": "second"},
            "geometry": {"default": "geometry.tool"},
            "animations": {"raise": "animation.test.raise"},
            "scripts": {
                "pre_animation": ["v.bits = q.property('test:word');"],
                "animate": [{"raise": "c.is_first_person"}]
            },
            "render_controllers": [
                {"controller.render.red": "q.has_property('test:word')"},
                {"controller.render.green": "q.property('test:mode') == 'green'"}
            ]
        }}
    })json"));
    attachable::GeometryLibrary geometry;
    geometry.Load(R"json({"format_version":"1.16.0","minecraft:geometry":[{
        "description":{"identifier":"geometry.tool"},
        "bones":[
            {"name":"mount","binding":"q.item_slot_to_bone_name(c.item_slot)"},
            {"name":"pixel0","parent":"mount","cubes":[{"origin":[0,0,0],"size":[1,1,1],"uv":[0,0]}]},
            {"name":"pixel1","parent":"mount","cubes":[{"origin":[2,0,0],"size":[1,1,1],"uv":[0,0]}]}
        ]}]})json");
    attachable::AnimationLibrary animations;
    animations.LoadAnimations(R"json({"animations":{"animation.test.raise":{"loop":true,
        "bones":{"mount":{"position":[0,5,0]}}}}})json");
    entity::RenderControllers controllers;
    json::Value doc;
    std::string error;
    EXPECT_TRUE(json::Value::Parse(R"json({"render_controllers":{
        "controller.render.red":{"textures":["Texture.red"],
            "part_visibility":[{"*":false},{"pixel0":"math.mod(v.bits,8)==1"}]},
        "controller.render.green":{"textures":["Texture.green"],
            "color":{"r":0.25,"g":"v.bits / 17","b":0},
            "part_visibility":[{"pixel*":0},{"pixel1":"math.mod(math.floor(v.bits/8),8)==2"}]}
    }})json",
                                   doc, error));
    entity::ParseRenderControllers(doc, controllers);
    const entity::RenderResources resources{geometry, animations, controllers};
    attachable::Attachables items([](const std::string&, Texture&) {
        return false;
    });
    entity::Entity owner;
    owner.props.Set("test:word", 17);
    owner.propText.Set("test:mode", "green");
    attachable::ItemState item;
    item.identifier = "test:blade";
    item.owner = &owner;
    item.resources = &resources;
    EXPECT_FALSE(items.Has(item.identifier));
    ServerPacks::Instance().AddDirectory(root.string());
    EXPECT_TRUE(items.HasMounted(item.identifier));
    for (bool first : {true, false}) {
        item.firstPerson = first;
        item.pose = first ? attachable::ItemPose::Pack : attachable::ItemPose::Native;
        const auto frame = items.Evaluate(item, 0);
        EXPECT_TRUE(frame.valid);
        EXPECT_EQ(frame.parts.size(), 2);
        if (frame.parts.size() != 2)
            continue;
        EXPECT_EQ(frame.parts[0].texture, "first");
        EXPECT_EQ(frame.parts[1].texture, "second");
        EXPECT_EQ(frame.parts[1].tint, glm::vec4(0.25f, 1, 0, 1));
        for (const auto& layer : frame.parts) {
            EXPECT_EQ(layer.quads.size(), 6);
            EXPECT_TRUE(layer.bound);
            for (const auto& quad : layer.quads)
                for (const auto& point : quad.p) {
                    EXPECT_GE(point.y, (first ? 5 : 0));
                    EXPECT_LE(point.y, (first ? 6 : 1));
                    EXPECT_TRUE(layer.texture == "first" ? point.x <= 1 : point.x >= 2);
                }
        }
    }
    owner.props.Set("test:word", 16);
    const auto changed = items.Evaluate(item, 0);
    ASSERT_EQ(changed.parts.size(), 1);
    EXPECT_EQ(changed.parts[0].texture, "second");
    owner.propText.Set("test:mode", "off");
    const auto hidden = items.Evaluate(item, 0);
    EXPECT_TRUE(hidden.valid);
    EXPECT_TRUE(hidden.parts.empty());
    item.owner = nullptr;
    const auto inactive = items.Evaluate(item, 0);
    EXPECT_TRUE(inactive.valid);
    EXPECT_TRUE(inactive.parts.empty());

    // A lookup always sees the current packs, even when they changed during a scan.
    items.PrepareServerIndex();
    ServerPacks::Instance().AddDirectory((root / "empty").string());
    items.PrepareServerIndex();
    EXPECT_TRUE(file::Write(root / "second/attachables/late.json", R"json({
        "minecraft:attachable": {"description": {"identifier": "test:late"}}})json"));
    ServerPacks::Instance().AddDirectory((root / "second").string());
    items.PrepareServerIndex();
    EXPECT_TRUE(items.HasMounted("test:late"));
    EXPECT_TRUE(items.HasMounted(item.identifier));
    // Dropping the loaded items does not read every file of the packs again.
    fs::remove_all(root);
    items.Clear();
    EXPECT_TRUE(items.HasMounted("test:late"));
    EXPECT_FALSE(items.Has("test:late"));
}

TEST(Attachable, ItemsOfPacksFollowTheirOwner) {
    test::TempDirectory pack;
    ASSERT_TRUE(file::Write(pack.Path() / "attachables/blade.json", R"json({
        "minecraft:attachable": {"description": {
            "identifier": "test:swung_blade",
            "textures": {"default": "blade"},
            "geometry": {"default": "geometry.blade"},
            "animations": {"swing": "animation.test.swing"},
            "scripts": {
                "initialize": ["v.first = 3;"],
                "pre_animation": ["c.owning_entity->v.swing > 0 ? {", "v.turn = c.owning_entity->v.swing;", "};",
                                  "t.seen = q.armor_value_of_test;", "v.seen = t.seen;"],
                "animate": ["swing"]
            },
            "render_controllers": ["controller.render.blade"]
        }}
    })json"));
    attachable::GeometryLibrary geometry;
    // A thin plate and one of the strips that make its edge, both one pixel of the texture wide.
    geometry.Load(R"json({"format_version":"1.16.0","minecraft:geometry":[{
        "description":{"identifier":"geometry.blade","texture_width":16,"texture_height":16},
        "bones":[{"name":"item","binding":"c.owning_entity->v.swing > 0 ? 'rightitem' : 'leftitem'","cubes":[
            {"origin":[-8,0,-0.5],"size":[16,16,1],"uv":{"north":{"uv":[0,0],"uv_size":[16,16]},
                                                         "south":{"uv":[16,0],"uv_size":[-16,16]}}},
            {"origin":[-8,0,-0.5],"size":[16,1,1],"uv":{"up":{"uv":[0,15.5],"uv_size":[16,0.25]}}},
            {"origin":[-1,4,-0.5],"size":[2,0.5,1],"uv":[0,0]}
        ]}]}]})json");
    attachable::AnimationLibrary animations;
    animations.LoadAnimations(R"json({"animations":{"animation.test.swing":{"loop":true,
        "bones":{"item":{"position":["v.first", "v.turn", "v.seen"]}}}}})json");
    entity::RenderControllers controllers;
    json::Value doc;
    std::string error;
    ASSERT_TRUE(json::Value::Parse(
        R"json({"render_controllers":{"controller.render.blade":{"textures":["Texture.default"]}}})json", doc,
        error));
    entity::ParseRenderControllers(doc, controllers);
    const entity::RenderResources resources{geometry, animations, controllers};
    attachable::Attachables items([](const std::string&, Texture&) {
        return false;
    });
    struct Owner : molang::Host {
        bool Query(const std::string& name, const molang::Args&, molang::Value& out) override {
            out = molang::Value::Num(7);
            return name == "armor_value_of_test";
        }
    } host;
    molang::VariableTable variables;
    variables.SetNumber(molang::Intern("swing"), 5);
    entity::Entity owner;
    attachable::ItemState item;
    item.identifier = "test:swung_blade";
    item.owner = &owner;
    item.resources = &resources;
    item.pose = attachable::ItemPose::Pack;
    item.ownerHost = &host;
    item.ownerVariables = &variables;
    ServerPacks::Instance().AddDirectory(pack.Path().string());
    const auto frame = items.Evaluate(item, 0);
    ASSERT_TRUE(frame.valid);
    ASSERT_EQ(frame.parts.size(), 1);
    ASSERT_EQ(frame.parts[0].quads.size(), 5) << "a box below one pixel has a top and a bottom";
    glm::vec3 low(INFINITY);
    for (const auto& quad : frame.parts[0].quads)
        for (const auto& point : quad.p)
            low = glm::min(low, point);
    EXPECT_NEAR(low.y, 5, 1e-3) << "a block over several lines reads the variables of the owner";
    EXPECT_NEAR(low.z, 6.5, 1e-3) << "the owner answers what the item does not know";
    // Else the plate and its edges look like two blades.
    for (const auto& quad : std::span(frame.parts[0].quads).first(3))
        for (int i = 0; i < 4; ++i)
            EXPECT_NEAR(quad.uv[i].x, (quad.p[i].x - low.x) / 16.0f, 1e-3);
}

TEST(PackScripts, AreAsLongAsTheirAuthorsWantThem) {
    const auto script = [](const std::vector<std::string>& lines) {
        std::string text = "[";
        for (const auto& line : lines)
            text += (text.size() > 1 ? ",\"" : "\"") + line + "\"";
        json::Value doc;
        std::string error;
        EXPECT_TRUE(json::Value::Parse(text + "]", doc, error)) << error;
        molang::Scope scope;
        for (const auto& expression : entity::ParseScript(&doc, "test"))
            expression->Eval(scope);
        return scope.variables.Number(molang::Intern("sum"));
    };
    EXPECT_EQ(script({"v.sum = 1;", "v.sum == 1 ? {", "v.sum = 4;", "};"}), 4);
    EXPECT_EQ(script({"v.sum = 1;", "v.sum == 2 ? {", "v.sum = 4;", "};"}), 1);
    EXPECT_EQ(script({"v.sum = 1;", "v.sum = v.sum +;", "v.sum = v.sum + 1;"}), 2)
        << "one bad line does not take the others with it";
    std::vector<std::string> many{"v.sum = 0;"};
    for (int i = 0; i < 5000; ++i)
        many.push_back("v.sum = v.sum + 1.0;");
    EXPECT_EQ(script(many), 5000) << "longer than 64 KiB";
    EXPECT_TRUE(entity::ParseScript(nullptr, "test").empty());
}

TEST(Attachable, KnowsAPackThatOnlyCopiesTheGame) {
    test::TempDirectory directory;
    const auto& root = directory.Path();
    const auto define = [&](const std::string& path, const std::string& item, const std::string& model) {
        EXPECT_TRUE(file::Write(root / path,
                                R"({"minecraft:attachable": {"description": {"identifier": "minecraft:)" +
                                    item + R"(", "geometry": {"default": "geometry.)" + model + R"("}}}})"));
    };
    define("game/attachables/bow.json", "bow", "bow_standby");
    define("game/attachables/trident.entity.json", "trident", "trident");
    define("pack/attachables/a.json", "bow", "bow_standby");
    define("pack/attachables/b.json", "trident", "golden_trident");
    define("pack/attachables/c.json", "stick", "wand");
    ServerPacks::Instance().AddDirectory((root / "pack").string());
    attachable::Attachables items([](const std::string&, Texture&) {
        return false;
    });
    items.Configure((root / "game").string());
    EXPECT_TRUE(items.HasMounted("minecraft:bow"));
    EXPECT_FALSE(items.HasOwnModel("minecraft:bow"));
    EXPECT_TRUE(items.HasOwnModel("minecraft:trident"));
    EXPECT_TRUE(items.HasOwnModel("minecraft:stick"));
    EXPECT_FALSE(items.HasOwnModel("minecraft:shield"));
    ServerPacks::Instance().Clear();
}

TEST(Attachable, ShowsWornPiecesAsIconsInTheHand) {
    test::TempDirectory directory;
    const auto define = [&](const std::string& item, const std::string& scripts) {
        EXPECT_TRUE(file::Write(directory.Path() / "attachables" / (item + ".json"),
                                R"({"minecraft:attachable": {"description": {"identifier": "test:)" + item +
                                    R"(", "geometry": {"default": "geometry.test"}, "scripts": )" + scripts +
                                    "}}}"));
    };
    define("boots", R"({"parent_setup": "variable.boot_layer_visible = 0.0;"})");
    define("hat", R"({"parent_setup": "variable.helmet_layer_visible = 0.0;",
                      "animate": [{"hold": "c.item_slot == 'main_hand'"}]})");
    define("gun", R"({"animate": ["hold"]})");
    ServerPacks::Instance().AddDirectory(directory.Path().string());
    attachable::Attachables items([](const std::string&, Texture&) {
        return false;
    });
    EXPECT_TRUE(items.HasMounted("test:boots"));
    EXPECT_FALSE(items.HasHeldModel("test:boots"));
    EXPECT_FALSE(items.HasOwnModel("test:boots"));
    EXPECT_TRUE(items.HasHeldModel("test:hat")) << "a hat that has a pose for the hand";
    EXPECT_TRUE(items.HasOwnModel("test:gun"));
    EXPECT_FALSE(items.HasHeldModel("test:other"));
    ServerPacks::Instance().Clear();
}

class AttachableTest : public testing::Test {
protected:
    AttachableTest() {
        s.host = &host;
    }
    TestHost host;
    molang::Scope s;
};

TEST_F(AttachableTest, GeometryInheritance) {
    attachable::GeometryLibrary library;
    library.Load(R"({"format_version": "1.8.0",
            "geometry.humanoid": {"bones": [
                {"name": "head", "pivot": [0, 24, 0],
                 "cubes": [{"origin": [-4, 24, -4], "size": [8, 8, 8], "uv": [0, 0]}]},
                {"name": "hat", "pivot": [0, 24, 0], "neverRender": true,
                 "cubes": [{"origin": [-4, 24, -4], "size": [8, 8, 8], "uv": [32, 0], "inflate": 0.5}]}]},
            "geometry.humanoid.custom:geometry.humanoid": {"bones": [
                {"name": "hat", "parent": "head", "pivot": [0, 24, 0],
                 "cubes": [{"origin": [-4, 24, -4], "size": [8, 8, 8], "uv": [32, 0], "inflate": 0.5}]}]},
            "geometry.sheep.sheared": {"bones": [
                {"name": "body", "pivot": [0, 19, 2],
                 "cubes": [{"origin": [-4, 13, -5], "size": [8, 16, 6], "uv": [28, 8]}]}]},
            "geometry.sheep:geometry.sheep.sheared": {"bones": [
                {"name": "body", "pivot": [0, 19, 2],
                 "cubes": [{"origin": [-4, 13, -5], "size": [8, 16, 6], "uv": [28, 8], "inflate": 1.75}]}]}
        })");
    const attachable::Geometry* custom = library.Find("geometry.humanoid.custom");
    EXPECT_NE(custom, nullptr);
    if (custom)
        for (const attachable::Bone& b : custom->bones)
            if (b.name == "hat") {
                EXPECT_FALSE(b.neverRender);
                EXPECT_EQ(b.cubes.size(), 1);
            }
    const attachable::Geometry* sheep = library.Find("geometry.sheep");
    EXPECT_NE(sheep, nullptr);
    if (sheep)
        for (const attachable::Bone& b : sheep->bones)
            if (b.name == "body")
                EXPECT_EQ(b.cubes.size(), 2);
}

TEST_F(AttachableTest, RotationsApplyInBedrockOrder) {
    const glm::vec4 wrist(0, -10, 0, 1);
    const auto left = perlin::attachable::EulerZYX({-90, 28.65f, 0}) * wrist;
    const auto right = perlin::attachable::EulerZYX({-90, -5.73f, 0}) * wrist;
    EXPECT_LT(left.x, -4);
    EXPECT_LT(left.z, -8);
    EXPECT_GT(right.x, .9f);
    EXPECT_LT(right.z, -9);
    const auto head = perlin::attachable::EulerZYX({0, 90, 0}) * glm::vec4(0, 0, -1, 0);
    EXPECT_LT(head.x, -.99f);
}

TEST_F(AttachableTest, BoneMatricesMatchTheReference) {}

TEST_F(AttachableTest, SkinMatchesTheMesh) {
    {
        std::mt19937 rng(313);
        auto same = [](const glm::mat4& a, const glm::mat4& b) {
            for (int c = 0; c < 4; ++c)
                for (int r = 0; r < 4; ++r)
                    if (std::bit_cast<uint32_t>(a[c][r]) != std::bit_cast<uint32_t>(b[c][r]))
                        return false;
            return true;
        };
        for (int trial = 0; trial < 1000; ++trial) {
            attachable::Geometry g;
            attachable::Pose pose;
            const auto component = [&] {
                return static_cast<float>(int(rng() % 100) - 50) * 0.25f;
            };
            for (int i = 0, n = 1 + int(rng() % 32); i < n; ++i) {
                attachable::Bone bone;
                bone.name = "bone" + std::to_string(i);
                bone.parent = i > 0 ? int(rng() % i) : -1;
                bone.pivot = {component(), component(), component()};
                bone.rotation = {component(), component(), component()};
                bone.neverRender = (rng() % 5 == 0);
                if (rng() % 4)
                    bone.cubes.emplace_back();
                if (rng() % 2)
                    pose[bone.name] = {{component(), component(), component()},
                                       {component(), component(), component()},
                                       glm::vec3(1.0f + component() * 0.01f)};
                g.bones.push_back(std::move(bone));
            }
            std::vector<glm::mat4> matrices;
            attachable::ComputeBoneMatrices(g, pose, nullptr, nullptr, matrices);
            attachable::BoneMatrixMemo memo;
            std::vector<glm::mat4> cached;
            for (int repeat = 0; repeat < 3; ++repeat) {
                attachable::ComputeBoneMatrices(g, pose, nullptr, nullptr, cached, &memo);
                ASSERT_EQ(memo.entries.size(), g.bones.size());
                for (size_t i = 0; i < matrices.size(); ++i) {
                    EXPECT_TRUE(same(matrices[i], cached[i]));
                    EXPECT_TRUE(memo.entries[i].valid);
                }
                if (repeat == 1 && !g.bones.empty()) {
                    pose[g.bones.front().name].position.x += 1.25f;
                    attachable::ComputeBoneMatrices(g, pose, nullptr, nullptr, matrices);
                }
            }
            for (const auto& bone : g.bones) {
                glm::mat4 old, current;
                glm::vec3 oldPivot, newPivot;
                EXPECT_TRUE(attachable::BoneWorld(g, pose, bone.name, old, oldPivot));
                EXPECT_TRUE(attachable::BoneWorldFromMatrices(g, matrices, bone.name, current, newPivot));
                EXPECT_TRUE(same(old, current));
                EXPECT_EQ(oldPivot, newPivot);
            }
            for (int group = 0; group < 3; ++group) {
                auto masked = matrices;
                const auto filter = [&](const std::string& name) {
                    return (name.back() - '0') % 3 == group;
                };
                size_t expected = 0;
                for (const auto& b : g.bones)
                    expected += !b.neverRender && !b.cubes.empty() && filter(b.name);
                EXPECT_EQ(attachable::MaskSkinBones(g, filter, masked), expected);
                for (size_t i = 0; i < g.bones.size(); ++i) {
                    const auto& b = g.bones[i];
                    EXPECT_TRUE(same(masked[i], !b.neverRender && !b.cubes.empty() && filter(b.name)
                                                    ? matrices[i]
                                                    : glm::mat4(0.0f)));
                }
            }
        }
    }
    // The non-cached CPU mesh path must still work; its transforms and the
    // cached skin path must agree even when the parent/attachment changes.
    {
        attachable::Geometry g;
        attachable::Bone root;
        root.name = "root";
        root.cubes.emplace_back();
        root.cubes.back().size = glm::vec3(2.0f);
        g.bones.push_back(root);
        attachable::Bone child = root;
        child.name = "child";
        child.parent = 0;
        child.pivot = {1, 2, 3};
        g.bones.push_back(child);
        g.textureWidth = g.textureHeight = 16;
        attachable::Pose pose;
        pose["root"].position = {2, 3, 4};
        attachable::BoneMatrixMemo memo;
        std::vector<glm::mat4> cached, reference;
        auto same = [](const glm::mat4& a, const glm::mat4& b) {
            for (int c = 0; c < 4; ++c)
                for (int r = 0; r < 4; ++r)
                    if (std::bit_cast<uint32_t>(a[c][r]) != std::bit_cast<uint32_t>(b[c][r]))
                        return false;
            return true;
        };
        for (int i = 0; i < 6; ++i) {
            glm::mat4 parent(1.0f);
            parent[3][0] = float(i);
            attachable::BoneWorlds attachment;
            if (i == 3)
                attachment["root"] = glm::mat4(1.0f);
            if (i == 2)
                pose["child"].rotation.y = 90.0f;
            if (i == 4)
                g.bones[1].pivot.z += 1.0f;
            if (i == 5)
                pose["child"].scale.x = 1.5f;
            attachable::ComputeBoneMatrices(g, pose, &parent, &attachment, reference);
            attachable::ComputeBoneMatrices(g, pose, &parent, &attachment, cached, &memo);
            ASSERT_EQ(cached.size(), 2);
            EXPECT_TRUE(same(cached[0], reference[0]));
            EXPECT_TRUE(same(cached[1], reference[1]));
            EXPECT_TRUE(memo.entries[0].valid);
            EXPECT_TRUE(memo.entries[1].valid);
            attachable::BuiltMesh mesh;
            attachable::BuildMesh(g, pose, {}, mesh, {}, &parent, false, &attachment);
            ASSERT_EQ(mesh.body.size(), 12);
            // Compare actual CPU-transformed mesh to skin vertices with the same matrices.
            std::vector<SkinVertex> vertices;
            std::vector<attachable::SkinBox> boxes;
            attachable::BuildSkin(g, false, vertices, boxes);
            ASSERT_EQ(vertices.size(), mesh.body.size() * 4);
            for (size_t v = 0; v < vertices.size() && v / 4 < mesh.body.size(); ++v) {
                const auto& vertex = vertices[v];
                const auto p = glm::vec3(cached[vertex.bone] * glm::vec4(vertex.x, vertex.y, vertex.z, 1.0f));
                const auto actual = mesh.body[v / 4].p[v % 4];
                EXPECT_LT(glm::length(actual - p), 1e-5f);
            }
        }
        // An unchanged key must reuse its stored local transform rather than
        // recomputing it. Use a sentinel only in this isolated test instance.
        memo.entries[1].local[3][0] += 100.0f;
        const auto sentinel = memo.entries[1].local;
        attachable::ComputeBoneMatrices(g, pose, nullptr, nullptr, cached, &memo);
        EXPECT_TRUE(same(memo.entries[1].local, sentinel));
        EXPECT_FALSE(same(cached[1], reference[1]));
        pose["child"].rotation.x += 1.0f;
        attachable::ComputeBoneMatrices(g, pose, nullptr, nullptr, cached, &memo);
        attachable::ComputeBoneMatrices(g, pose, nullptr, nullptr, reference);
        EXPECT_TRUE(same(cached[1], reference[1]));
    }
}

TEST_F(AttachableTest, MolangExpressions) {
    EXPECT_EQ(Eval("1 + 2 * 3", s), 7);
    EXPECT_EQ(Eval("(1 + 2) * 3", s), 9);
    EXPECT_EQ(Eval("-4 + 10 / 4", s), -1.5);
    EXPECT_EQ(Eval("1 < 2 && 3 >= 3", s), 1);
    EXPECT_EQ(Eval("0 || !1", s), 0);
    EXPECT_EQ(Eval("c.is_first_person ? -5.5 : 0.5", s), -5.5);
    EXPECT_EQ(Eval("q.life_time * 2.0f", s), 4.0);
    EXPECT_NEAR(Eval("math.sin(90)", s), 1.0, 1e-9);
    EXPECT_EQ(Eval("math.clamp(12, 0.0, 1.0f)", s), 1.0);
    EXPECT_EQ(Eval("math.lerp(0, 10, 0.25)", s), 2.5);
    EXPECT_EQ(Eval("variable.a = 3; variable.b = variable.a * 2; return variable.b + 1;", s), 7);
    EXPECT_EQ(Eval("variable.a = 3; variable.b = variable.a * 2; variable.b + 1", s), 0);
    EXPECT_EQ(Eval("variable.charge = math.clamp((100 - (query.use - 0.5 + 1.0)) / 10.0, 0.0, 1.0f);", s), 0);
    EXPECT_EQ(s.variables["charge"].n, 1.0);
    EXPECT_EQ(Eval("return 5; 9", s), 5);
    EXPECT_EQ(Eval("'a' == 'A'", s), 0);
    EXPECT_EQ(Eval("'a' == 'a'", s), 1);
    EXPECT_EQ(Eval("'a' == 'b'", s), 0);
    EXPECT_EQ(Eval("variable.nothing", s), 0);
}

TEST_F(AttachableTest, MolangArrays) {
    s.arrays["array.frames"] = {molang::Value::Str("geometry.default"), molang::Value::Str("geometry.p0")};
    EXPECT_EQ(molang::Expr::Parse("array.frames[1]")->Eval(s).s, "geometry.p0");
    EXPECT_EQ(molang::Expr::Parse("array.frames[9]")->Eval(s).s, "geometry.p0");
    EXPECT_FALSE(molang::Expr::Parse("1 +")->Ok());
}

TEST_F(AttachableTest, PackAnimationsOverrideTheDefaults) {
    attachable::AnimationLibrary pack, javaOverrides;
    pack.LoadAnimations(R"({"animations":{"animation.test":{"animation_length":1},
            "animation.fallback":{"animation_length":4}}})");
    javaOverrides.LoadAnimations(R"({"animations":{"animation.test":{"animation_length":2}}})");
    const auto length = [](const attachable::Animation* animation) {
        return animation ? animation->length : -1.0f;
    };
    EXPECT_EQ(length(pack.Find("animation.test")), 1.0f);
    EXPECT_EQ(length(pack.Find("animation.test", &javaOverrides)), 2.0f);
    EXPECT_EQ(length(pack.Find("animation.fallback", &javaOverrides)), 4.0f);
    EXPECT_EQ(pack.Find("animation.missing", &javaOverrides), nullptr);
    pack.LoadAnimations(R"({"animations":{"animation.test":false}})", &javaOverrides);
    EXPECT_EQ(length(pack.Find("animation.test", &javaOverrides)), 2.0f);
    pack.LoadAnimations(R"({"animations":{"animation.test":{"animation_length":3}}})", &javaOverrides);
    EXPECT_EQ(length(pack.Find("animation.test")), 3.0f);
    EXPECT_EQ(length(pack.Find("animation.test", &javaOverrides)), 3.0f);
    EXPECT_EQ(javaOverrides.Find("animation.test"), nullptr);
}

TEST(ResourceNames, KeepOnlyWhatNeverChanges) {
    molang::Scope scope;
    std::string buffer;
    const auto read = [&](const char* text) {
        return entity::ResourceName(molang::Expr::Parse(text)).read(scope, buffer);
    };
    EXPECT_EQ(read("Texture.Default_Outer"), "default_outer");
    EXPECT_EQ(read("1 ? Geometry.baby : Geometry.default"), "baby");
    EXPECT_EQ(read("2"), "default");
    EXPECT_EQ(entity::ResourceName().read(scope, buffer), "default");
    const entity::ResourceName chosen(molang::Expr::Parse("v.small ? Geometry.Baby : Geometry.adult"));
    EXPECT_EQ(chosen.read(scope, buffer), "adult");
    scope.variables["small"] = molang::Value::Num(1);
    EXPECT_EQ(chosen.read(scope, buffer), "baby");
}

TEST_F(AttachableTest, KeyFramesAreInterpolated) {
    attachable::AnimationLibrary lib;
    lib.LoadAnimations(R"({"animations": {"animation.t": {"loop": true, "bones": {"Arm": {
        "position": {"0": [0, 0, 0], "1.0": [10, 20, 0]}, "rotation": ["c.is_first_person ? 38.0 : 0.0", 0, 0]}}}}})");
    const attachable::Animation* a = lib.Find("animation.t");
    ASSERT_NE(a, nullptr);
    attachable::Pose pose;
    attachable::Apply(*a, s, 0.5f, 1.0f, pose);
    EXPECT_NEAR(pose["arm"].position.x, 5.0f, 1e-4f);
    EXPECT_NEAR(pose["arm"].position.y, 10.0f, 1e-4f);
    EXPECT_EQ(pose["arm"].rotation.x, 38.0f);
    attachable::Pose blended;
    attachable::Apply(*a, s, 0.5f, 0.25f, blended);
    EXPECT_NEAR(blended["arm"].position.x, 1.25f, 1e-4f);
    EXPECT_NEAR(blended["arm"].rotation.x, 9.5f, 1e-4f);
}

TEST_F(AttachableTest, SmoothKeyFrames) {
    attachable::AnimationLibrary sampling;
    sampling.LoadAnimations(R"({"animations":{
            "animation.curve":{"bones":{"body":{"scale":[2],"position":{
                "0":[0,0,0],"1":{"post":[0,0,0],"lerp_mode":"catmullrom"},
                "2":[10,0,0],"3":[10,0,0]}}}},
            "animation.timing":{"bones":{"body":{"rotation":{
                "0":{"pre":[9,0,0],"post":["q.key_frame_lerp_time * 20",0,0]},
                "1":{"pre":["q.key_frame_lerp_time() * 20",0,0],"post":[40,0,0]}
            }}}}
        }})");
    const auto* curve = sampling.Find("animation.curve");
    const auto* timing = sampling.Find("animation.timing");
    ASSERT_TRUE(curve);
    EXPECT_TRUE(timing);
    if (curve && timing) {
        molang::Scope context;
        context.host = &host;
        context.cacheQueries = true;
        context.keyFrameLerpTime = 0.625;
        const auto& channel = curve->bones.at("body").position;
        EXPECT_EQ(curve->length, 3);
        EXPECT_NEAR(channel.Eval(context, 1.25f).x, 2.03125f, 1e-5f);
        EXPECT_EQ(channel.Eval(context, 1).x, 0);
        EXPECT_EQ(channel.Eval(context, 2).x, 10);
        EXPECT_EQ(curve->bones.at("body").scale.Eval(context, 0), glm::vec3(2));
        const auto& rotation = timing->bones.at("body").rotation;
        EXPECT_EQ(rotation.Eval(context, 0).x, 0);
        EXPECT_NEAR(rotation.Eval(context, 0.25f).x, 5, 1e-5f);
        EXPECT_NEAR(rotation.Eval(context, 0.75f).x, 15, 1e-5f);
        EXPECT_EQ(rotation.Eval(context, 1).x, 40);
        EXPECT_EQ(context.keyFrameLerpTime, 0.625);
    }
}

TEST_F(AttachableTest, VanillaAnimationsAndGeometry) {
    const std::string root = perlin::test::vanillaPack();
    if (root.empty())
        GTEST_SKIP() << "set PERLIN_VANILLA_PACK to the extracted vanilla resource pack";
    attachable::AnimationLibrary vanilla;
    vanilla.LoadAnimations(Slurp(root + "/animations/bow.animation.json"));
    vanilla.LoadAnimations(Slurp(root + "/animations/shield.animation.json"));
    vanilla.LoadAnimations(Slurp(root + "/animations/sheep.animation.json"));
    const auto* grazing = vanilla.Find("animation.sheep.grazing.v2");
    EXPECT_TRUE(grazing);
    if (grazing) {
        const float actual = grazing->bones.at("head").rotation.Eval(s, 0.6f).x;
        const double expected = 180.0 * (0.2 + 0.07 * std::sin(0.25 * 1644.39 * 3.141592653589793 / 180.0));
        EXPECT_NEAR(actual, expected, 0.001);
    }
    vanilla.LoadControllers(Slurp(root + "/animation_controllers/shield.animation_controllers.json"));
    EXPECT_NE(vanilla.Find("animation.bow.wield"), nullptr);
    EXPECT_NE(vanilla.Find("animation.bow.wield_first_person_pull"), nullptr);
    EXPECT_NE(vanilla.FindController("controller.animation.shield.wield"), nullptr);
    attachable::GeometryLibrary geos;
    geos.Load(Slurp(root + "/models/entity/bow.geo.json"));
    geos.Load(Slurp(root + "/models/entity/shield.geo.json"));
    const attachable::Geometry* bow = geos.Find("geometry.bow_standby");
    ASSERT_NE(bow, nullptr);
    ASSERT_EQ(bow->bones.size(), 1);
    EXPECT_EQ(bow->bones[0].meshes.size(), 1);
    const attachable::Geometry* shield = geos.Find("geometry.shield");
    ASSERT_NE(shield, nullptr);
    ASSERT_EQ(shield->bones.size(), 1);
    EXPECT_EQ(shield->bones[0].cubes.size(), 2);
    if (shield) {
        attachable::BuiltMesh mesh;
        attachable::BuildMesh(*shield, {}, {}, mesh);
        EXPECT_EQ(mesh.body.size(), 12);
    }
    if (bow) {
        Texture t;
        t.width = t.height = 2;
        t.pixels = {255, 255, 255, 255, 0, 0, 0, 0, 0, 0, 0, 0, 255, 255, 255, 255};
        attachable::BuiltMesh mesh;
        attachable::BuildMesh(
            *bow, {},
            [&](const std::string&) {
                return &t;
            },
            mesh);
        ASSERT_EQ(mesh.extras.size(), 1);
        EXPECT_GT(mesh.extras[0].quads.size(), 2);
    }
}

// Corners and texture pixels of a 4x6x3 box at 10, 20, as the Bedrock client lays it out.
TEST(BedrockBoxLayout, MatchesTheClient) {
    attachable::Geometry rig;
    rig.textureWidth = 64;
    rig.textureHeight = 32;
    auto& bone = rig.bones.emplace_back();
    auto& box = bone.cubes.emplace_back();
    box.size = {4, 6, 3};
    box.uv = {10, 20};
    struct Corner {
        glm::vec3 normal, at;
        glm::vec2 pixel;
    };
    constexpr float e = 1.0f / 32;
    const Corner corners[] = {
        // front, back
        {{0, 0, -1}, {4, 6, 0}, {17 - e, 23 + e}},
        {{0, 0, -1}, {0, 0, 0}, {13 + e, 29 - e}},
        {{0, 0, 1}, {0, 6, 3}, {24 - e, 23 + e}},
        {{0, 0, 1}, {4, 0, 3}, {20 + e, 29 - e}},
        // sides
        {{1, 0, 0}, {4, 6, 3}, {20 - e, 23 + e}},
        {{1, 0, 0}, {4, 0, 0}, {17 + e, 29 - e}},
        {{-1, 0, 0}, {0, 6, 0}, {13 - e, 23 + e}},
        {{-1, 0, 0}, {0, 0, 3}, {10 + e, 29 - e}},
        // top and bottom, which both continue the front
        {{0, 1, 0}, {4, 6, 3}, {17 - e, 20 + e}},
        {{0, 1, 0}, {0, 6, 0}, {13 + e, 23 - e}},
        {{0, -1, 0}, {4, 0, 0}, {21 - e, 23 - e}},
        {{0, -1, 0}, {0, 0, 3}, {17 + e, 20 + e}},
    };
    std::vector<SkinVertex> vertices;
    std::vector<attachable::SkinBox> bounds;
    attachable::BuildSkin(rig, true, vertices, bounds, attachable::BoxLayout::Bedrock);
    ASSERT_EQ(vertices.size(), 24u);
    for (const Corner& c : corners) {
        const auto found = std::ranges::find_if(vertices, [&](const SkinVertex& v) {
            return glm::vec3(v.nx, v.ny, v.nz) == c.normal && glm::vec3(v.x, v.y, v.z) == c.at;
        });
        ASSERT_NE(found, vertices.end());
        EXPECT_NEAR(found->u * 64, c.pixel.x, 1e-4f) << c.normal.x << c.normal.y << c.normal.z;
        EXPECT_NEAR(found->v * 32, c.pixel.y, 1e-4f) << c.normal.x << c.normal.y << c.normal.z;
    }

    // A mirrored box swaps left and right, and a flat one has no sides.
    box.mirror = true;
    attachable::BuildSkin(rig, true, vertices, bounds, attachable::BoxLayout::Bedrock);
    const auto front = std::ranges::find_if(vertices, [](const SkinVertex& v) {
        return v.nz == -1 && glm::vec3(v.x, v.y, v.z) == glm::vec3(0, 6, 0);
    });
    ASSERT_NE(front, vertices.end());
    EXPECT_NEAR(front->u * 64, 17 - e, 1e-4f);
    box.size.y = 0.5f;
    attachable::BuildSkin(rig, true, vertices, bounds, attachable::BoxLayout::Bedrock);
    EXPECT_EQ(vertices.size(), 8u);
}
