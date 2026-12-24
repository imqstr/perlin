#include "../support/TestData.hpp"
#include "ScreenFixture.hpp"
#include "client/systems/entity/EntityRenderer.hpp"
#include "client/systems/hand/HandRenderer.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <map>
#include <set>
#include <thread>
#include <utility>
#include <vector>

namespace perlin {
    namespace {
        // Runs the skinning program of the graphics card, then lets the renderer pose the same layer itself.
        struct SkinRecorder final : test::UiRenderer {
            std::map<uint32_t, std::vector<SkinVertex>> skins;
            std::vector<UiVertex> shader;
            glm::mat4 head{1};
            struct Layer {
                uint32_t skin;
                std::vector<glm::mat4> bones;
            };
            std::vector<Layer> layers;
            float worst = 0;
            int worstColor = 0;
            size_t compared = 0, missingBones = 0, notFinite = 0, mismatched = 0;

            uint32_t UiCreateSkin(const SkinVertex* v, uint32_t count) override {
                skins[next].assign(v, v + (count & ~3u));
                return next++;
            }
            bool UiSkinValid(uint32_t skin) const override {
                return skins.contains(skin);
            }
            void UiDestroySkin(uint32_t skin) override {
                skins.erase(skin);
            }
            static uint32_t quantize(float x) {
                return static_cast<uint32_t>(std::clamp(x, 0.0f, 1.0f) * 255.0f + 0.5f);
            }
            uint32_t UiCreateSkinnedFrameMesh(uint32_t skin, const SkinDraw& d) override {
                shader.clear();
                auto& layer = layers.emplace_back(skin);
                layer.bones.resize(d.boneCount);
                std::memcpy(layer.bones.data(), d.bones, d.boneCount * sizeof(glm::mat4));
                const auto& vertices = skins.at(skin);
                for (size_t i = 0; i < vertices.size(); ++i) {
                    const SkinVertex& s = vertices[i];
                    if (s.bone >= d.boneCount) {
                        ++missingBones;
                        continue;
                    }
                    const float* c = d.bones + s.bone * 16;
                    if (s.u < 0.5f && s.v < 0.25f)
                        std::memcpy(&head[0][0], c, sizeof(head));
                    const bool hidden = c[15] == 0;
                    const auto turn = [&](const float* m, int stride, glm::vec3 v) {
                        return glm::vec3(m[0], m[1], m[2]) * v.x +
                               glm::vec3(m[stride], m[stride + 1], m[stride + 2]) * v.y +
                               glm::vec3(m[2 * stride], m[2 * stride + 1], m[2 * stride + 2]) * v.z;
                    };
                    const glm::vec3 p = turn(c, 4, {s.x, s.y, s.z}) + glm::vec3(c[12], c[13], c[14]);
                    if (hidden) {
                        EXPECT_EQ(p, glm::vec3(0));
                        continue;
                    }
                    float lit = 1;
                    glm::vec3 color(d.tint[0], d.tint[1], d.tint[2]);
                    if (!d.flat) {
                        if (d.shade) {
                            const glm::vec3 n = turn(c, 4, {s.nx, s.ny, s.nz});
                            const float length = glm::dot(n, n);
                            if (length > 1e-12f) {
                                const glm::vec3 r = turn(d.rot, 3, n / std::sqrt(length));
                                const glm::vec3 a = glm::normalize(glm::vec3(0.2f, 1, -0.7f));
                                const glm::vec3 b = glm::normalize(glm::vec3(-0.2f, 1, 0.7f));
                                lit = std::min(
                                    1.0f,
                                    (std::max(0.0f, glm::dot(r, a)) + std::max(0.0f, glm::dot(r, b))) * 0.6f +
                                        0.4f);
                            }
                        }
                        color *= glm::vec3(d.light[0], d.light[1], d.light[2]) * lit;
                    }
                    shader.push_back({p.x, p.y, p.z,
                                      quantize(d.tint[3]) << 24 | quantize(color.b) << 16 |
                                          quantize(color.g) << 8 | quantize(color.r),
                                      s.u * d.uvScale[0] + d.uvOffset[0],
                                      s.v * d.uvScale[1] + d.uvOffset[1]});
                }
                pending = true;
                return 0;
            }
            std::vector<UiDraw> draws;
            void UiSubmit(UiLayer, const UiDraw& draw) override {
                draws.push_back(draw);
            }
            bool pending = false;
            uint32_t UiCreateFrameQuadMesh(const UiVertex* v, uint32_t count) override {
                if (std::exchange(pending, false)) {
                    if (count != shader.size()) {
                        ++mismatched;
                        return next++;
                    }
                    for (uint32_t i = 0; i < count; ++i) {
                        const UiVertex &a = v[i], &b = shader[i];
                        if (!std::isfinite(a.x + a.y + a.z))
                            ++notFinite;
                        worst =
                            std::max({worst, std::abs(a.x - b.x), std::abs(a.y - b.y), std::abs(a.z - b.z),
                                      16 * std::abs(a.u - b.u), 16 * std::abs(a.v - b.v)});
                        for (int shift = 0; shift < 32; shift += 8)
                            worstColor = std::max(worstColor, std::abs(int(a.abgr >> shift & 255) -
                                                                       int(b.abgr >> shift & 255)));
                        ++compared;
                    }
                }
                return next++;
            }
        };

        class EntitySkinning : public testing::Test {
        protected:
            void SetUp() override {
                const std::string root = test::vanillaPack();
                if (root.empty())
                    GTEST_SKIP() << "no vanilla pack";
                test::G().uiAssets.Configure(root, nullptr);
                renderer.Initialize(recorder);
                for (int i = 0; i < 3000 && !renderer.Resources().animations.Find("animation.humanoid.move");
                     ++i) {
                    renderer.PrepareAssets();
                    std::this_thread::sleep_for(std::chrono::milliseconds(10));
                }
                renderer.PrepareAssets();
                in.bedrockAnimations = true;
                in.firstPerson = false;
                in.playerPos = in.camera = {0, 0, 0};
                in.dt = 1.0f / 240;
            }
            void TearDown() override {
                renderer.Shutdown();
                test::G().uiAssets.Configure({}, nullptr);
            }
            void expectSamePose() const {
                EXPECT_LT(recorder.worst, 1e-4f);
                EXPECT_LE(recorder.worstColor, 1);
                EXPECT_EQ(recorder.missingBones, 0u);
                EXPECT_EQ(recorder.notFinite, 0u);
                EXPECT_EQ(recorder.mismatched, 0u);
            }
            void draw(const std::vector<entity::Entity>& actors) {
                in.time += in.dt;
                recorder.draws.clear();
                recorder.layers.clear();
                renderer.Render(actors, in);
                // Textures are decoded in the background, a layer waits for its own.
                if (recorder.draws.empty())
                    std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
            static entity::Entity player() {
                static const auto skin = [] {
                    auto data = std::make_shared<entity::SkinData>();
                    data->skinWidth = data->skinHeight = 64;
                    data->skinRgba.assign(64 * 64 * 4, 255);
                    data->geometryName = "geometry.humanoid.custom";
                    return data;
                }();
                entity::Entity e;
                e.type = "minecraft:player";
                e.runtimeId = 5;
                e.isPlayer = e.isSelf = e.onGround = true;
                e.moveSerial = 1;
                e.skin = skin;
                return e;
            }
            SkinRecorder recorder;
            entity::EntityRenderer renderer{test::G().uiAssets, test::G().mcFont, test::G().blockRegistry,
                                            test::G().serverPacks, test::G().materials};
            entity::EntityRenderer::FrameIn in;
        };
    }

    TEST_F(EntitySkinning, EveryMobMatchesTheShader) {
        const std::filesystem::path pack = std::filesystem::path(test::vanillaPack()) / "entity";
        size_t mobs = 0;
        for (const auto& file : std::filesystem::directory_iterator(pack)) {
            entity::Entity e;
            e.runtimeId = 7;
            e.type = "minecraft:" + file.path().stem().stem().string();
            SCOPED_TRACE(e.type);
            const size_t before = recorder.compared;
            for (int i = 0; i < 240; ++i) {
                e.pos = e.prevPos = {i * 0.01, 0, 4};
                e.yaw = e.headYaw = static_cast<float>(i);
                e.flags = i >= 100 ? entity::flag::Baby : 0;
                draw({e});
                // Old versions of a mob have no definition of their own.
                if (i == 60 && recorder.compared == before)
                    break;
            }
            mobs += recorder.compared > before;
            renderer.ResetReplayViews();
        }
        EXPECT_GT(mobs, 80u);
        expectSamePose();
    }

    TEST_F(EntitySkinning, PlayersMatchTheShader) {
        using namespace entity::flag;
        entity::Entity e = player();
        for (const uint64_t flags :
             std::initializer_list<uint64_t>{0, Sneaking, Swimming, Gliding, Riding, SpinAttack, Baby}) {
            e.flags = flags;
            for (int i = 0; i < 120; ++i) {
                e.pos.x += 0.02;
                e.headYaw = e.yaw = static_cast<float>(i);
                in.ownAttackTime = static_cast<float>(i % 60) / 60;
                draw({e});
            }
        }
        EXPECT_GT(recorder.compared, 0u);
        expectSamePose();
    }

    TEST_F(EntitySkinning, MenuDollFacesTheCursor) {
        entity::Entity doll = player();
        const int clip[4] = {0, 0, 100, 100};
        const auto yawOf = [](const glm::vec3& forward) {
            return glm::degrees(std::atan2(forward.x, forward.z));
        };
        for (int i = 0; i < 960; ++i) {
            const float across = 400 * std::sin(i * 0.05f) * (i % 240 < 200 ? 1.0f : 0.0f);
            const float turn = std::atan(across / 40);
            doll.yaw = 20 * turn;
            doll.headYaw = 40 * turn;
            in.time += in.dt;
            recorder.draws.clear();
            renderer.RenderDoll(doll, in, 50, 50, 30, clip);
            if (recorder.draws.empty())
                continue;
            glm::mat4 model;
            std::memcpy(&model[0][0], recorder.draws.front().model, sizeof(model));
            // The model's own forward axis is mirrored.
            ASSERT_NEAR(std::remainder(yawOf(-glm::vec3(model[2])) + doll.yaw, 360.0f), 0, 0.01f) << i;
            ASSERT_NEAR(yawOf(glm::vec3(recorder.head[2])), doll.headYaw - doll.yaw, 0.01f) << i;
        }
    }

    TEST_F(EntitySkinning, SwimmingPaperDollIsRaised) {
        entity::Entity doll = player();
        const int clip[4] = {0, 0, 100, 100};
        const auto height = [&](uint64_t flags) {
            doll.flags = flags;
            in.time += in.dt;
            recorder.draws.clear();
            renderer.RenderDoll(doll, in, 50, 50, 30, clip, 22.5f, true);
            return recorder.draws.at(0).model[13];
        };
        const float standing = height(0);
        EXPECT_FLOAT_EQ(height(entity::flag::Swimming), standing - 0.8f * 30);
        EXPECT_FLOAT_EQ(height(entity::flag::Sneaking), standing);
    }
    TEST_F(EntitySkinning, ArmorFollowsTheMob) {
        HandRenderer hands;
        hands.Initialize(recorder);
        renderer.SetItemRenderer(&hands);
        renderer.PrepareAssets();
        const auto keyOf = [](const std::vector<SkinVertex>& v) {
            return std::string(reinterpret_cast<const char*>(v.data()), v.size() * sizeof(SkinVertex));
        };
        std::map<std::string, const attachable::Geometry*> rigs;
        renderer.Resources().geometries.ForEach([&](const attachable::Geometry& g) {
            std::vector<SkinVertex> vertices;
            std::vector<attachable::SkinBox> boxes;
            attachable::BuildSkin(g, true, vertices, boxes);
            if (!vertices.empty())
                rigs.emplace(keyOf(vertices), &g);
        });
        const auto walk = [&](const char* type, uint64_t baby) {
            SCOPED_TRACE(type);
            const char* worn[] = {"minecraft:diamond_helmet", "minecraft:diamond_chestplate",
                                  "minecraft:diamond_leggings", "minecraft:diamond_boots"};
            entity::Entity e;
            e.runtimeId = 9;
            e.type = type;
            e.flags = baby;
            std::ranges::copy(worn, e.armor);
            float apart = 0, turned = 0;
            size_t joints = 0;
            std::set<std::string> armor;
            for (int i = 0; i < 480; ++i) {
                e.pos.x += 0.01;
                e.prevPos = e.pos;
                e.swingSerial = i / 100;
                e.flags =
                    baby | (i > 200 ? entity::flag::Sneaking : 0) | (i > 300 ? entity::flag::Riding : 0);
                draw({e});
                const attachable::Geometry* body = nullptr;
                std::vector<glm::mat4> pose;
                for (const auto& layer : recorder.layers) {
                    const auto rig = rigs.find(keyOf(recorder.skins[layer.skin]));
                    if (rig == rigs.end())
                        continue;
                    if (!rig->second->id.contains(".armor.")) {
                        if (!body) {
                            body = rig->second;
                            pose = layer.bones;
                        }
                        continue;
                    }
                    if (!body)
                        continue;
                    armor.insert(rig->second->id);
                    for (size_t b = 0; b < layer.bones.size(); ++b) {
                        const auto& bone = rig->second->bones[b];
                        const auto same = std::ranges::find(body->bones, bone.name, &attachable::Bone::name);
                        if (layer.bones[b][3][3] == 0 || same == body->bones.end())
                            continue;
                        const glm::mat4& joint = pose[same - body->bones.begin()];
                        if (joint[3][3] == 0)
                            continue;
                        apart = std::max(apart, glm::distance(layer.bones[b] * glm::vec4(bone.pivot, 1),
                                                              joint * glm::vec4(same->pivot, 1)));
                        for (int axis = 0; axis < 3; ++axis)
                            turned = std::max(turned, glm::distance(layer.bones[b][axis], joint[axis]));
                        ++joints;
                    }
                }
            }
            EXPECT_GT(joints, 0u);
            EXPECT_LT(apart, 1e-3f);
            EXPECT_LT(turned, 1e-4f);
            renderer.ResetReplayViews();
            return armor;
        };
        for (const char* type :
             {"minecraft:zombie", "minecraft:husk", "minecraft:drowned", "minecraft:zombie_villager_v2",
              "minecraft:zombie_pigman", "minecraft:skeleton", "minecraft:wither_skeleton",
              "minecraft:piglin", "minecraft:armor_stand"})
            EXPECT_EQ(walk(type, 0).size(), 4u);
        for (const char* type :
             {"minecraft:zombie", "minecraft:husk", "minecraft:drowned", "minecraft:zombie_villager_v2",
              "minecraft:zombie_pigman", "minecraft:piglin"})
            for (const auto& id : walk(type, entity::flag::Baby))
                EXPECT_TRUE(id.starts_with("geometry.humanoid.baby.armor.")) << id;
        renderer.SetItemRenderer(nullptr);
    }
}
