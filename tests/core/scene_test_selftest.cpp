#include "client/systems/diagnostics/BenchmarkDriver.hpp"
#include "client/application/SceneActors.hpp"
#include <gmock/gmock.h>
#include <gtest/gtest.h>
#include <chrono>
#include <cmath>
#include <map>
#include <random>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {
    using namespace perlin;
    using namespace bench;

    TEST(SceneTest, Presets) {
        std::map<std::string, std::string> env;
        const auto parse = [&] {
            return ParseScene([&](const char* key) -> std::string_view {
                return env[key];
            });
        };
        env["PERLIN_SCENE_TEST_ENTITIES"] = "8192";
        EXPECT_EQ(parse().id, Scene::None);
        std::set<std::string_view> names;
        for (const auto& preset : presets) {
            env = {{preset.flag, "1"}};
            const auto parsed = parse();
            EXPECT_TRUE(parsed.error.empty());
            EXPECT_EQ(parsed.id, preset.id);
            EXPECT_TRUE(names.insert(preset.name).second);
            if (parsed.id == Scene::Armor32) {
                EXPECT_EQ(parsed.distance, 32);
                EXPECT_EQ(parsed.actors, 1000);
            }
            env = {{"PERLIN_SCENE_TEST", preset.name}};
            EXPECT_EQ(parse().id, parsed.id);
            Settings s;
            s.scene = parsed.id;
            s.sceneActors = parsed.actors;
            s.requestedDistance = parsed.distance;
            s.warmupSeconds = .25;
            s.seconds = 1;
            Driver driver(s, {});
            Driver::Observation o;
            o.frameStart = Driver::TimePoint{} + std::chrono::seconds(1);
            auto action = driver.Step(o);
            EXPECT_TRUE(action.join && action.join->seed == s.seed && action.join->mode == 6);
            o.liveExists = o.worldReady = o.worldLive = o.hasSession = true;
            o.x = -5;
            o.y = 70;
            o.z = 37;
            driver.Step(o);
            std::vector<entity::Entity> actors;
            for (int i = 1; i <= 5; ++i) {
                o.frameStart += std::chrono::milliseconds(250);
                action = driver.Step(o);
                const auto pose = ScenePose(parsed.id, i * .25);
                EXPECT_TRUE(action.pose && action.pose->x == o.x + pose.x && action.pose->y == o.y + pose.y &&
                            action.pose->z == o.z + pose.z);
                EXPECT_TRUE(std::isfinite(pose.yaw));
                EXPECT_LT(std::abs(pose.pitch), 90);
                UpdateSceneActors(actors, s, *action.pose, i * .25);
                EXPECT_EQ(actors.size(), size_t(parsed.actors));
                for (size_t j = 0; j < actors.size(); ++j) {
                    const auto& actor = actors[j];
                    EXPECT_FALSE(actor.type.empty());
                    EXPECT_TRUE(actor.localOnly);
                    EXPECT_FALSE(actor.isSelf);
                    EXPECT_FALSE(actor.HiddenByMetadata());
                    EXPECT_TRUE(!j || actor.runtimeId > actors[j - 1].runtimeId);
                    EXPECT_TRUE(std::isfinite(actor.pos.x));
                    EXPECT_TRUE(std::isfinite(actor.pos.y));
                    EXPECT_TRUE(std::isfinite(actor.pos.z));
                    if (parsed.id == Scene::Items) {
                        EXPECT_TRUE(actor.isItem);
                        EXPECT_FALSE(actor.itemName.empty());
                    }
                    if (parsed.id == Scene::Armor || parsed.id == Scene::Armor32) {
                        EXPECT_TRUE(actor.isPlayer);
                        EXPECT_FALSE(actor.mainHand.empty());
                        EXPECT_FALSE(actor.offHand.empty());
                        for (size_t slot = 0; slot < 4; ++slot)
                            EXPECT_FALSE(actor.armor[slot].empty());
                    }
                    if (parsed.id == Scene::Labels)
                        EXPECT_FALSE(actor.NameTagText().empty());
                }
            }
            EXPECT_TRUE(action.finished);
            EXPECT_EQ(driver.Current().FrameTimes().size(), 4);
            Report report;
            report.settings = s;
            report.stats = Compute(driver.Current().FrameTimes());
            report.telemetry.scenePeakDrawn = 37;
            report.telemetry.samples = 4;
            report.telemetry.selectionMs = 2.5;
            const auto json = ToJson(report);
            EXPECT_THAT(json, testing::HasSubstr("\"mean_selection_ms\": 0.625"));
            EXPECT_THAT(json, testing::HasSubstr("\"mean_gpu_ms\": null"));
            EXPECT_THAT(json, testing::HasSubstr("\"peak_drawn\": 37"));
            EXPECT_THAT(json, testing::HasSubstr("\"path\": \"" + std::string(preset.name) + "\""));
        }
        env = {{"PERLIN_SCENE_TEST_CROWD", "1"}, {"PERLIN_SCENE_TEST_ARMOR", "1"}};
        EXPECT_FALSE(parse().error.empty());
        env = {{"PERLIN_SCENE_TEST", "unknown"}};
        EXPECT_FALSE(parse().error.empty());
        env = {{"PERLIN_SCENE_TEST", "combined"},       {"PERLIN_SCENE_TEST_DISTANCE", "128"},
               {"PERLIN_SCENE_TEST_ENTITIES", "50000"}, {"PERLIN_SCENE_TEST_SEED", "9999999999"},
               {"PERLIN_SCENE_TEST_SECONDS", "120"},    {"PERLIN_SCENE_TEST_WARMUP", "0"}};
        const auto test = parse();
        EXPECT_TRUE(test.error.empty());
        EXPECT_EQ(test.actors, 50000);
        EXPECT_EQ(test.distance, 128);
        EXPECT_EQ(test.seed, 9999999999ull);
        EXPECT_EQ(test.warmup, 0);
        EXPECT_EQ(test.seconds, 120);
        for (const auto* raw : {"1", "129", "8trailing", "-2", "9999999999999999999999999"}) {
            env["PERLIN_SCENE_TEST_DISTANCE"] = raw;
            EXPECT_FALSE(parse().error.empty());
        }
    }

    TEST(SceneTest, ActorCopies) {
        entity::Entity actor;
        actor.type = "minecraft:zombie";
        actor.attributes.Set("minecraft:health", {0, 20, 20});
        entity::CollisionActor solid;
        EXPECT_TRUE(entity::CopyCollisionActor(actor, solid));
        EXPECT_TRUE(solid.mob);
        EXPECT_FALSE(entity::CopyCollisionActor(actor, solid, false));
        actor.flags = entity::flag::Stackable;
        EXPECT_TRUE(entity::CopyCollisionActor(actor, solid, false));
        EXPECT_FALSE(solid.mob);
        EXPECT_TRUE(solid.stackable);
        actor.propText.Set("c", "3");
        actor.propText.Set("a", "1");
        auto copy = actor;
        actor.propText.Set("b", "2");
        EXPECT_FALSE(copy.propText.contains("b"));
        EXPECT_EQ(copy.propText.begin()->first, "a");
        copy.propText.Set("b", "other");
        copy = actor;
        EXPECT_EQ(copy.propText.at("b"), "2");
        actor = {};
        copy = actor;
        EXPECT_EQ(copy.propText.size(), 0);
        EXPECT_EQ(copy.attributes.size(), 0);
    }

    TEST(SceneTest, PropertyOrdering) {
        // Reordering, mutation after copies and vector relocation must all
        // preserve the old ordered map behaviour with no stale lookups.
        std::mt19937 rng(8509);
        std::vector<entity::SnapshotProperties<std::string>> fast(16);
        std::vector<std::map<std::string, std::string>> ref(16);
        for (int step = 0; step < 5000; ++step) {
            const auto dst = rng() % 16, src = rng() % 16;
            switch (rng() % 5) {
            case 0:
                fast[dst] = fast[src];
                ref[dst] = ref[src];
                break;
            case 1:
                std::swap(fast[dst], fast[src]);
                std::swap(ref[dst], ref[src]);
                break;
            case 2:
                fast[dst] = {};
                ref[dst].clear();
                break;
            default: {
                const auto key = "key" + std::to_string(rng() % 32);
                const auto value = std::to_string(step);
                fast[dst].Set(key, value);
                ref[dst][key] = value;
                break;
            }
            }
            for (size_t i = 0; i < ref.size(); ++i) {
                EXPECT_EQ(ref[i].size(), fast[i].size());
                auto it = fast[i].begin();
                for (const auto& [name, value] : ref[i]) {
                    EXPECT_EQ(it->first, name);
                    EXPECT_EQ(it->second, value);
                    EXPECT_EQ(fast[i].at(name), value);
                    ++it;
                }
            }
        }
    }
}
