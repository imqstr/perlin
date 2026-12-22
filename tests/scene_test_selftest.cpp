#ifdef NDEBUG
#undef NDEBUG
#endif
#include "client/systems/diagnostics/BenchmarkDriver.hpp"
#include "client/application/SceneActors.hpp"
#include <cassert>
#include <chrono>
#include <cmath>
#include <iostream>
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

    size_t CheckScenePresets() {
        std::map<std::string, std::string> env;
        const auto parse = [&] {
            return ParseScene([&](const char* key) -> std::string_view {
                return env[key];
            });
        };
        env["PERLIN_SCENE_TEST_ENTITIES"] = "8192";
        assert(parse().id == Scene::None);
        std::set<std::string_view> names;
        for (const auto& preset : presets) {
            env = {{preset.flag, "1"}};
            const auto parsed = parse();
            assert(parsed.error.empty() && parsed.id == preset.id);
            assert(names.insert(preset.name).second);
            if (parsed.id == Scene::Armor32)
                assert(parsed.distance == 32 && parsed.actors == 1000);
            env = {{"PERLIN_SCENE_TEST", preset.name}};
            assert(parse().id == parsed.id);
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
            assert(action.join && action.join->seed == s.seed && action.join->mode == 6);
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
                assert(action.pose && action.pose->x == o.x + pose.x && action.pose->y == o.y + pose.y &&
                       action.pose->z == o.z + pose.z);
                assert(std::isfinite(pose.yaw) && std::abs(pose.pitch) < 90);
                UpdateSceneActors(actors, s, *action.pose, i * .25);
                assert(actors.size() == size_t(parsed.actors));
                for (size_t j = 0; j < actors.size(); ++j) {
                    const auto& actor = actors[j];
                    assert(!actor.type.empty() && actor.localOnly && !actor.isSelf &&
                           !actor.HiddenByMetadata());
                    assert(!j || actor.runtimeId > actors[j - 1].runtimeId);
                    assert(std::isfinite(actor.pos.x) && std::isfinite(actor.pos.y) &&
                           std::isfinite(actor.pos.z));
                    if (parsed.id == Scene::Items)
                        assert(actor.isItem && !actor.itemName.empty());
                    if (parsed.id == Scene::Armor || parsed.id == Scene::Armor32) {
                        assert(actor.isPlayer && !actor.mainHand.empty() && !actor.offHand.empty());
                        for (size_t slot = 0; slot < 4; ++slot)
                            assert(!actor.armor[slot].empty());
                    }
                    if (parsed.id == Scene::Labels)
                        assert(!actor.NameTagText().empty());
                }
            }
            assert(action.finished && driver.Current().FrameTimes().size() == 4);
            Report report;
            report.settings = s;
            report.stats = Compute(driver.Current().FrameTimes());
            report.telemetry.scenePeakDrawn = 37;
            report.telemetry.samples = 4;
            report.telemetry.selectionMs = 2.5;
            const auto json = ToJson(report);
            assert(json.find("\"mean_selection_ms\": 0.625") != std::string::npos);
            assert(json.find("\"mean_gpu_ms\": null") != std::string::npos);
            assert(json.find("\"peak_drawn\": 37") != std::string::npos);
            assert(json.find("\"path\": \"" + std::string(preset.name) + "\"") != std::string::npos);
        }
        env = {{"PERLIN_SCENE_TEST_CROWD", "1"}, {"PERLIN_SCENE_TEST_ARMOR", "1"}};
        assert(!parse().error.empty());
        env = {{"PERLIN_SCENE_TEST", "unknown"}};
        assert(!parse().error.empty());
        env = {{"PERLIN_SCENE_TEST", "combined"},       {"PERLIN_SCENE_TEST_DISTANCE", "128"},
               {"PERLIN_SCENE_TEST_ENTITIES", "50000"}, {"PERLIN_SCENE_TEST_SEED", "9999999999"},
               {"PERLIN_SCENE_TEST_SECONDS", "120"},    {"PERLIN_SCENE_TEST_WARMUP", "0"}};
        const auto test = parse();
        assert(test.error.empty() && test.actors == 50000 && test.distance == 128 &&
               test.seed == 9999999999ull && test.warmup == 0 && test.seconds == 120);
        for (const auto* raw : {"1", "129", "8trailing", "-2", "9999999999999999999999999"}) {
            env["PERLIN_SCENE_TEST_DISTANCE"] = raw;
            assert(!parse().error.empty());
        }
        return names.size();
    }

    void CheckActorCopies() {
        entity::Entity actor;
        actor.type = "minecraft:zombie";
        actor.attributes.Set("minecraft:health", {0, 20, 20});
        entity::CollisionActor solid;
        assert(entity::CopyCollisionActor(actor, solid) && solid.mob);
        assert(!entity::CopyCollisionActor(actor, solid, false));
        actor.flags = entity::flag::Stackable;
        assert(entity::CopyCollisionActor(actor, solid, false) && !solid.mob && solid.stackable);
        actor.propText.Set("c", "3");
        actor.propText.Set("a", "1");
        auto copy = actor;
        actor.propText.Set("b", "2");
        assert(!copy.propText.contains("b") && copy.propText.begin()->first == "a");
        copy.propText.Set("b", "other");
        copy = actor;
        assert(copy.propText.at("b") == "2");
        actor = {};
        copy = actor;
        assert(copy.propText.size() == 0 && copy.attributes.size() == 0);
    }

    void CheckPropertyOrdering() {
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
                assert(ref[i].size() == fast[i].size());
                auto it = fast[i].begin();
                for (const auto& [name, value] : ref[i]) {
                    assert(it->first == name && it->second == value && fast[i].at(name) == value);
                    ++it;
                }
            }
        }
    }
}

int main() {
    const size_t presetCount = CheckScenePresets();
    CheckActorCopies();
    CheckPropertyOrdering();
    std::cout << presetCount
              << " scene presets, timed driver, overrides, collision and property isolation passed\n";
}
