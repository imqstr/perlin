#pragma once
#include "../support/TestData.hpp"
#include "client/systems/actor/EntityTracker.hpp"
#include "client/systems/entity/EntityHost.hpp"
#include "client/systems/entity/EntityRenderer.hpp"
#include "client/systems/entity/EntityView.hpp"
#include "client/systems/resources/ServerPacks.hpp"
#include "client/systems/sprites/UiAssets.hpp"
#include "client/systems/text/McFont.hpp"
#include "util/FileIo.hpp"
#include "util/JsonValue.hpp"
#include "util/Strings.hpp"
#include "world/level/block/Blocks.hpp"

#include <cmath>
#include <filesystem>
#include <gtest/gtest.h>
#include <map>
#include <set>

namespace perlin::test {
    using namespace perlin::entity;

    // Private members of the renderer, so that the mobs go through the code of the game.
    template <class Tag, auto Member> struct Expose {
        friend constexpr auto reach(Tag) {
            return Member;
        }
    };
    struct Assets {
        friend constexpr auto reach(Assets);
    };
    struct Choose {
        friend constexpr auto reach(Choose);
    };
    struct Advance {
        friend constexpr auto reach(Advance);
    };
    struct BuildLayers {
        friend constexpr auto reach(BuildLayers);
    };
    template struct Expose<Assets, &EntityRenderer::assets>;
    template struct Expose<Choose, &EntityRenderer::ChooseAnimations>;
    template struct Expose<Advance, &EntityRenderer::AdvanceView>;
    template struct Expose<BuildLayers, &EntityRenderer::Build>;

    template <class View>
    std::type_identity<View> viewOf(bool (EntityRenderer::*)(const Entity&, View&,
                                                             const EntityRenderer::FrameIn&) const);
    template <class View, class Layer>
    std::type_identity<Layer> layerOf(bool (EntityRenderer::*)(const Entity&, View&,
                                                               const EntityRenderer::FrameIn&,
                                                               std::vector<Layer>&, float&, bool));
    using View = decltype(viewOf(reach(Advance{})))::type;
    using Layer = decltype(layerOf(reach(BuildLayers{})))::type;

    inline const std::vector<std::string> kFightingMobs{
        "zombie",         "husk",           "drowned",     "zombie_villager", "zombie_villager_v2",
        "zombie_pigman",  "skeleton",       "stray",       "wither_skeleton", "bogged",
        "parched",        "creeper",        "spider",      "cave_spider",     "enderman",
        "slime",          "magma_cube",     "sulfur_cube", "witch",           "evocation_illager",
        "evocation_fang", "vindicator",     "pillager",    "ravager",         "vex",
        "guardian",       "elder_guardian", "blaze",       "ghast",           "happy_ghast",
        "piglin",         "piglin_brute",   "hoglin",      "zoglin",          "warden",
        "breeze",         "creaking",       "wither",      "ender_dragon",    "shulker",
        "phantom",        "silverfish",     "endermite",   "camel_husk",      "zombie_nautilus",
        "iron_golem",     "snow_golem",
    };
    inline const std::vector<std::string> kPeacefulMobs{
        "allay",
        "armadillo",
        "armor_stand",
        "arrow",
        "axolotl",
        "bat",
        "bee",
        "camel",
        "cat",
        "chest_minecart",
        "chicken",
        "cod",
        "command_block_minecart",
        "copper_golem",
        "cow",
        "dolphin",
        "donkey",
        "ender_crystal",
        "fishing_hook",
        "fox",
        "frog",
        "glow_squid",
        "goat",
        "hopper_minecart",
        "horse",
        "leash_knot",
        "llama",
        "minecart",
        "mooshroom",
        "mule",
        "nautilus",
        "ocelot",
        "panda",
        "parrot",
        "pig",
        "polar_bear",
        "pufferfish",
        "rabbit",
        "salmon",
        "sheep",
        "skeleton_horse",
        "sniffer",
        "squid",
        "strider",
        "tadpole",
        "thrown_trident",
        "tnt_minecart",
        "trader_llama",
        "tropicalfish",
        "turtle",
        "villager",
        "villager_v2",
        "wandering_trader",
        "wolf",
        "zombie_horse",
    };
    inline const std::vector<std::string>& everyMob() {
        static const auto mobs = [] {
            auto all = kFightingMobs;
            all.insert(all.end(), kPeacefulMobs.begin(), kPeacefulMobs.end());
            return all;
        }();
        return mobs;
    }

    struct Pack {
        ui::UiAssets ui;
        ui::McFont font;
        material::Registry materials;
        EntityRenderer renderer{ui, font, BlockRegistry::Instance(), ServerPacks::Instance(), materials};

        Pack() {
            assets().Configure(vanillaPack());
        }
        EntityAssets& assets() {
            return renderer.*reach(Assets{});
        }
        const ClientEntityDef& mob(const std::string& type) {
            const auto* def = assets().Entity("minecraft:" + type);
            if (!def)
                throw std::runtime_error("the pack has no " + type);
            return *def;
        }
        static Pack& instance() {
            static Pack pack;
            return pack;
        }
    };

    // One mob on a server that ticks 20 times a second, drawn at any rate.
    class Stage {
    public:
        static constexpr uint64_t id = 7;
        EntityTracker tracker;
        View view;
        float speed = 0.0f; // blocks per tick
        glm::dvec3 pos{0.5, 64.0, 0.5};
        float pitch = 0.0f, yaw = 0.0f, headYaw = 0.0f;
        std::vector<Layer> layers;
        float scale = 0.0f;

        explicit Stage(const std::string& type, int64_t uniqueId = 9) {
            tracker.AddEntity(id, uniqueId, "minecraft:" + type, pos, 0, 0, 0, 0, 1, 0, 0, 0);
            in.playerModel = PlayerModel::Bedrock;
            in.bedrockAnimations = true;
            in.firstPerson = false;
            in.maxDistance = 1000.0f;
            (renderer().*reach(Choose{}))(in);
        }

        std::vector<glm::mat4> frame(double dt) {
            clock += dt;
            while (clock >= nextTick) {
                nextTick += 0.05;
                pos.z += speed;
                tracker.TickInterpolation();
                tracker.Move(id, pos, pitch, yaw, headYaw, true, EntityTracker::MoveKind::Lerp);
            }
            in.time = 100.0 + clock;
            in.dt = static_cast<float>(dt);
            in.partialTick = static_cast<float>(1.0 - (nextTick - clock) / 0.05);
            Entity actor;
            tracker.Find(id, actor);
            (renderer().*reach(Advance{}))(actor, view, in);
            layers.clear();
            built = (renderer().*reach(BuildLayers{}))(actor, view, in, layers, scale, false);
            std::vector<glm::mat4> bones;
            for (const auto& layer : layers)
                bones.insert(bones.end(), layer.bones.begin(), layer.bones.end());
            return bones;
        }

        std::vector<glm::mat4> run(double seconds, double fps = 240.0) {
            std::vector<glm::mat4> bones;
            for (int i = 0; i < static_cast<int>(seconds * fps); ++i)
                bones = frame(1.0 / fps);
            return bones;
        }

        bool built = false;
        EntityRenderer::FrameIn in;

    private:
        static EntityRenderer& renderer() {
            return Pack::instance().renderer;
        }
        double clock = 0.0, nextTick = 0.05;
    };

    inline bool finite(const std::vector<glm::mat4>& bones) {
        for (const auto& bone : bones)
            for (int i = 0; i < 16; ++i)
                if (!std::isfinite(bone[i / 4][i % 4]))
                    return false;
        return true;
    }

    // The largest distance, in model pixels, that a point one block away from a bone's origin moves.
    inline float distance(const std::vector<glm::mat4>& a, const std::vector<glm::mat4>& b) {
        if (a.size() != b.size())
            return INFINITY;
        float most = 0.0f;
        for (size_t i = 0; i < a.size(); ++i)
            for (const glm::vec4 point :
                 {glm::vec4(16, 0, 0, 1), glm::vec4(0, 16, 0, 1), glm::vec4(0, 0, 16, 1)})
                most = std::max(most, glm::length(glm::vec3(a[i] * point - b[i] * point)));
        return most;
    }

    // Every script of the definitions, as text.
    class Scripts {
    public:
        static const Scripts& instance() {
            static const Scripts scripts;
            return scripts;
        }
        const json::Value& entity(const ClientEntityDef& def) const {
            return entities.at(def.identifier);
        }
        std::vector<std::string> of(const ClientEntityDef& def) const {
            std::vector<std::string> out;
            collect(entities.at(def.identifier), out);
            std::set<std::string> ids;
            for (const auto& [name, id] : def.animations)
                ids.insert(id);
            for (const auto& [name, id] : def.controllers)
                ids.insert(id);
            for (const auto& controller : def.renderControllers)
                ids.insert(controller.id);
            for (const auto& id : ids)
                if (const auto found = parts.find(id); found != parts.end())
                    collect(found->second, out);
            return out;
        }

    private:
        Scripts() {
            const std::filesystem::path root = vanillaPack();
            read(root / "animations", "animations");
            read(root / "animation_controllers", "animation_controllers");
            read(root / "render_controllers", "render_controllers");
            for (const auto& path : files(root / "entity")) {
                const auto doc = parse(path);
                const auto* description = doc.Find("minecraft:client_entity")->Find("description");
                const auto id = str::Lower(description->Find("identifier")->StringOr(""));
                if (const auto* scripts = description->Find("scripts"))
                    entities[id] = *scripts;
                else
                    entities[id] = {};
            }
        }
        // Older definitions first, as the game reads them.
        static std::vector<std::filesystem::path> files(const std::filesystem::path& folder) {
            std::vector<std::filesystem::path> out;
            for (const auto& entry : std::filesystem::recursive_directory_iterator(folder))
                if (entry.path().extension() == ".json")
                    out.push_back(entry.path());
            std::ranges::sort(out, {}, [](const auto& path) {
                return std::pair(!path.filename().string().contains(".v1."), path.string());
            });
            return out;
        }
        static json::Value parse(const std::filesystem::path& path) {
            json::Value doc;
            std::string text, error;
            if (!file::Read(path, text) || !json::Value::Parse(text, doc, error))
                throw std::runtime_error(path.string() + ": " + error);
            return doc;
        }
        void read(const std::filesystem::path& folder, const char* key) {
            for (const auto& path : files(folder)) {
                const auto doc = parse(path);
                if (const auto* list = doc.Find(key))
                    for (const auto& [id, value] : list->ObjectOrEmpty())
                        parts[id] = value;
            }
        }
        static void collect(const json::Value& value, std::vector<std::string>& out) {
            if (value.IsString())
                out.push_back(str::Lower(value.StringOrEmpty()));
            for (const auto& item : value.ArrayOrEmpty())
                collect(item, out);
            for (const auto& [name, item] : value.ObjectOrEmpty())
                collect(item, out);
        }
        std::map<std::string, json::Value> parts, entities;
    };

    class VanillaMobs : public testing::Test {
    protected:
        void SetUp() override {
            if (vanillaPack().empty())
                GTEST_SKIP() << "PERLIN_VANILLA_PACK is not set";
        }
    };
}
