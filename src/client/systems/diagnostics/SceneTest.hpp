#pragma once

#include <charconv>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <string_view>
#include <system_error>
#include <type_traits>

namespace perlin::bench {
    enum class Scene {
        None,
        Horizon,
        Flight,
        Stream,
        Spin,
        Warp,
        Dive,
        Storm,
        Crowd,
        Swarm,
        Items,
        Armor,
        Armor32,
        Labels,
        Combined
    };
    struct Preset {
        Scene id;
        const char* name;
        const char* flag;
        int distance, actors;
    };
    inline constexpr Preset presets[] = {
        {Scene::Horizon, "horizon", "PERLIN_SCENE_TEST_HORIZON", 64, 0},
        {Scene::Flight, "flight", "PERLIN_SCENE_TEST_FLIGHT", 64, 0},
        {Scene::Stream, "stream", "PERLIN_SCENE_TEST_STREAM", 48, 0},
        {Scene::Spin, "spin", "PERLIN_SCENE_TEST_SPIN", 48, 0},
        {Scene::Warp, "warp", "PERLIN_SCENE_TEST_WARP", 32, 0},
        {Scene::Dive, "dive", "PERLIN_SCENE_TEST_DIVE", 32, 0},
        {Scene::Storm, "storm", "PERLIN_SCENE_TEST_STORM", 32, 0},
        {Scene::Crowd, "crowd", "PERLIN_SCENE_TEST_CROWD", 16, 4096},
        {Scene::Swarm, "swarm", "PERLIN_SCENE_TEST_SWARM", 16, 10000},
        {Scene::Items, "items", "PERLIN_SCENE_TEST_ITEMS", 16, 8192},
        {Scene::Armor, "armor", "PERLIN_SCENE_TEST_ARMOR", 16, 1536},
        {Scene::Armor32, "armor32", "PERLIN_SCENE_TEST_ARMOR32", 32, 1000},
        {Scene::Labels, "labels", "PERLIN_SCENE_TEST_LABELS", 16, 2048},
        {Scene::Combined, "combined", "PERLIN_SCENE_TEST_COMBINED", 64, 4096}};
    inline std::string_view SceneName(Scene id) {
        for (const auto& preset : presets)
            if (id == preset.id)
                return preset.name;
        return {};
    }

    struct SceneRequest {
        Scene id = Scene::None;
        int distance = 0, actors = 0, seconds = 60, warmup = 15;
        uint64_t seed = 8675309;
        std::string output, error;
    };

    // Settings alone must never take over an ordinary client session.
    template <class Lookup> SceneRequest ParseScene(Lookup get) {
        SceneRequest test;
        const auto name = get("PERLIN_SCENE_TEST");
        for (const auto& preset : presets) {
            const auto flag = get(preset.flag);
            if (!flag.empty() && flag != "1" && flag != "0") {
                test.error = std::string(preset.flag) + " must be 0 or 1";
                return test;
            }
            if (name != preset.name && flag != "1")
                continue;
            if (test.id != Scene::None || (!name.empty() && name != preset.name)) {
                test.error = "Select exactly one PERLIN_SCENE_TEST preset";
                return test;
            }
            test.id = preset.id;
            test.distance = preset.distance;
            test.actors = preset.actors;
        }
        if (test.id == Scene::None) {
            if (!name.empty())
                test.error = "Unknown PERLIN_SCENE_TEST preset";
            return test;
        }
        const auto number = [&](const char* key, auto& dst, uint64_t lo, uint64_t hi) {
            const auto raw = get(key);
            if (raw.empty() || !test.error.empty())
                return;
            uint64_t value = 0;
            const auto* end = raw.data() + raw.size();
            const auto result = std::from_chars(raw.data(), end, value);
            if (result.ec != std::errc{} || result.ptr != end || value < lo || value > hi) {
                test.error = std::string(key) + " must be between " + std::to_string(lo) + " and " +
                             std::to_string(hi);
                return;
            }
            dst = static_cast<std::remove_reference_t<decltype(dst)>>(value);
        };
        number("PERLIN_SCENE_TEST_DISTANCE", test.distance, 2, 128);
        number("PERLIN_SCENE_TEST_ENTITIES", test.actors, 0, 50000);
        number("PERLIN_SCENE_TEST_SECONDS", test.seconds, 1, 3600);
        number("PERLIN_SCENE_TEST_WARMUP", test.warmup, 0, 600);
        number("PERLIN_SCENE_TEST_SEED", test.seed, 1, 0x7fffffffffffffffull);
        test.output = get("PERLIN_SCENE_TEST_OUTPUT");
        return test;
    }
    inline SceneRequest SceneFromEnvironment() {
        return ParseScene([](const char* key) -> std::string_view {
            const char* value = std::getenv(key);
            return value ? value : "";
        });
    }
}
