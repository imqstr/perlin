#include "../support/TempDirectory.hpp"
#include "MobStage.hpp"
#include "client/systems/resources/PackDefinitions.hpp"
#include "client/systems/resources/PackInfo.hpp"
#include "client/systems/resources/TexturePack.hpp"

#include <gmock/gmock.h>

namespace {
    using namespace perlin;
    using namespace perlin::test;
    using testing::Contains;
    using testing::ElementsAre;
    using testing::Not;
    using Kind = PackSetting::Kind;
    using Names = std::vector<std::string>;

    constexpr const char* kManifest = R"({
        "format_version": 3,
        "header": {"name": "Box", "description": "", "uuid": "11111111-2222-3333-4444-555555555555"},
        "settings": [
            {"type": "label", "text": "pack.colors"},
            {"type": "slider", "text": "Color", "name": "test:color", "min": 0, "max": 10, "step": 1, "default": 2},
            {"type": "slider", "text": "Backwards", "name": "test:wrong", "min": 5, "max": 5, "default": 5},
            {"type": "toggle", "text": "Glow", "name": "test:glow", "default": true},
            {"type": "dropdown", "text": "Shape", "name": "test:shape", "default": "round",
             "options": [{"name": "square", "text": "Square"}, {"name": "round", "text": "Round"}]},
            {"type": "multiselect", "text": "On", "name": "test:on", "default": ["pigs"],
             "options": [{"name": "pigs", "text": "Pigs"}, {"name": "cows", "text": "Cows"}]}],
        "subpacks": [{"folder_name": "low", "name": "Low", "memory_tier": 0},
                     {"folder_name": "high", "name": "High", "memory_tier": 8},
                     {"folder_name": "../out", "name": "Out", "memory_tier": 0}]
    })";

    // The player of the game with a box around it, whose image follows a setting.
    constexpr const char* kPlayer =
        R"({"format_version": "1.10.0", "minecraft:client_entity": {"description": {
        "identifier": "minecraft:player",
        "materials": {"default": "entity_alphatest", "box": "box"},
        "textures": {"default": "textures/entity/steve", "red": "textures/box/red", "blue": "textures/box/blue"},
        "geometry": {"default": "geometry.humanoid.custom", "box": "geometry.test.box"},
        "scripts": {"scale": "0.9375", "animate": ["root", "raise"]},
        "animations": {"root": "controller.animation.player.root", "raise": "animation.test.raise"},
        "render_controllers": [
            {"controller.render.player.third_person": "!variable.is_first_person"},
            {"controller.render.test.box": "!variable.is_first_person && !query.is_in_ui"}]}}})";
    constexpr const char* kController = R"({"format_version": "1.8.0", "render_controllers": {
        "controller.render.test.box": {"geometry": "Geometry.box", "materials": [{"*": "Material.box"}],
        "textures": ["query.get_pack_setting('test:color') == 2 ? Texture.red : Texture.blue"]}}})";
    constexpr const char* kGeometry = R"({"format_version": "1.12.0", "minecraft:geometry": [{
        "description": {"identifier": "geometry.test.box", "texture_width": 16, "texture_height": 16},
        "bones": [{"name": "box", "pivot": [0, 0, 0],
                   "cubes": [{"origin": [-8, 0, -8], "size": [16, 32, 16], "uv": [0, 0]}]}]}]})";
    constexpr const char* kAnimation = R"({"format_version": "1.8.0", "animations": {
        "animation.test.raise": {"loop": true, "bones": {
            "box": {"position": [0, 5, 0]}, "rightArm": {"rotation": [-90, 0, 0]}, "root": {"position": [0, 9, 0]}}}}})";

    PackOptions Read(const std::string& manifest) {
        json::Value parsed;
        std::string error;
        EXPECT_TRUE(json::Value::Parse(manifest, parsed, error)) << error;
        return ReadPackOptions(parsed, "file.mcpack");
    }

    class PlayerPack : public testing::Test {
    protected:
        void write(const std::string& path, const std::string& text) {
            ASSERT_TRUE(file::Write(directory.Path() / "packs" / path, text));
        }
        void writeBox(const std::string& name) {
            write(name + "/manifest.json", kManifest);
            write(name + "/entity/player.entity.json", kPlayer);
            write(name + "/render_controllers/box.render_controllers.json", kController);
            write(name + "/models/entity/box.geo.json", kGeometry);
            write(name + "/animations/box.animation.json", kAnimation);
            write(name + "/materials/entity.material",
                  R"({"materials": {"version": "1.0.0", "box:entity_alphatest": {}}})");
        }
        std::vector<std::string> open(const std::vector<std::string>& names) {
            std::string error;
            EXPECT_TRUE(images().OpenStack((directory.Path() / "packs").string(), names, error)) << error;
            return UnpackDefinitions(images(), directory.Path() / "unpacked");
        }
        void TearDown() override {
            images().SetChoices(nullptr);
            images().Close();
        }
        static TexturePack& images() {
            return TexturePack::Instance();
        }
        TempDirectory directory;
        PackChoices choices;
    };

    TEST_F(PlayerPack, ReadsTheSettingsOfTheManifest) {
        const PackOptions pack = Read(kManifest);
        EXPECT_EQ(pack.id, "11111111-2222-3333-4444-555555555555");
        ASSERT_EQ(pack.settings.size(), 5u) << "a slider without a range is left out";
        EXPECT_EQ(pack.settings[0].kind, Kind::Label);
        EXPECT_EQ(std::get<float>(pack.settings[1].initial), 2);
        EXPECT_TRUE(std::get<bool>(pack.settings[2].initial));
        EXPECT_THAT(std::get<Names>(pack.settings[3].initial), ElementsAre("round"));
        EXPECT_EQ(pack.settings[4].options.size(), 2u);
        EXPECT_EQ(pack.subpacks.size(), 2u) << "a folder outside of the pack is left out";
        EXPECT_TRUE(pack.Adjustable());
        EXPECT_FALSE(Read("{}").Adjustable());
        EXPECT_EQ(Read("{}").id, "file.mcpack");
    }

    TEST_F(PlayerPack, RemembersWhatThePlayerChose) {
        const std::string saved = (directory.Path() / "pack_settings.json").string();
        const PackOptions pack = Read(kManifest);
        const auto& color = pack.settings[1];
        const auto& shape = pack.settings[3];
        choices.Load(saved);
        choices.Set(pack, color, 30.0f);
        choices.Set(pack, pack.settings[2], false);
        choices.Set(pack, shape, Names{"gone"});
        choices.Set(pack, pack.settings[4], Names{"cows", "pigs"});
        choices.ChooseSubpack(pack, 0);
        ASSERT_TRUE(choices.Save());

        PackChoices again;
        again.Load(saved);
        EXPECT_EQ(std::get<float>(again.Value(pack, color)), 10) << "stays within the slider";
        EXPECT_FALSE(std::get<bool>(again.Value(pack, pack.settings[2])));
        EXPECT_THAT(std::get<Names>(again.Value(pack, shape)), ElementsAre("square"));
        EXPECT_EQ(again.ChosenSubpack(pack, UINT64_MAX), 0);

        ActivePackSettings active;
        active.Add(pack, again);
        EXPECT_EQ(active.Number("test:color"), 10);
        EXPECT_FALSE(active.Enabled("test:glow"));
        EXPECT_TRUE(active.Selected("test:on", "cows"));
        EXPECT_FALSE(active.Selected("test:shape", "round"));
        EXPECT_EQ(active.Number("test:glow"), 0) << "a switch is no number";

        again.Reset(pack);
        EXPECT_EQ(std::get<float>(again.Value(pack, color)), 2);
    }

    TEST_F(PlayerPack, PicksTheBestFolderForTheMemory) {
        const PackOptions pack = Read(kManifest);
        EXPECT_EQ(choices.ChosenSubpack(pack, 4ull << 30), 1);
        EXPECT_EQ(choices.ChosenSubpack(pack, 1ull << 30), 0);
        EXPECT_EQ(choices.ChosenSubpack(Read("{}"), 4ull << 30), -1);
    }

    TEST_F(PlayerPack, OpensTheChosenFolderOverThePack) {
        write("Tiers/manifest.json", kManifest);
        write("Tiers/ui/hud.json", "base");
        write("Tiers/ui/other.json", "base");
        write("Tiers/subpacks/low/ui/hud.json", "low");
        write("Tiers/subpacks/high/ui/hud.json", "high");
        const PackOptions pack = Read(kManifest);
        images().SetChoices(&choices);
        for (const auto& [index, name] : {std::pair{0, "low"}, {1, "high"}}) {
            choices.ChooseSubpack(pack, index);
            open({"Tiers"});
            EXPECT_THAT(images().ReadTextLayers("ui/hud.json"), ElementsAre("base", name));
            EXPECT_THAT(images().ReadTextLayers("ui/other.json"), ElementsAre("base"));
        }
        ASSERT_EQ(images().Options().size(), 1u);
        EXPECT_EQ(images().Options()[0].settings.size(), 5u);
    }

    TEST_F(PlayerPack, UnpacksDefinitionsBelowThoseOfAServer) {
        writeBox("Box");
        write("Low/attachables/sword.json", "{}");
        write("Low/textures/flame.json", "{}");
        const auto folders = open({"Box", "Low"});
        ASSERT_EQ(folders.size(), 2u);
        EXPECT_TRUE(std::filesystem::exists(folders[0] + "/attachables/sword.json"))
            << "the lowest comes first";
        EXPECT_FALSE(std::filesystem::exists(folders[0] + "/textures"));
        EXPECT_TRUE(std::filesystem::exists(folders[1] + "/entity/player.entity.json"));
        EXPECT_EQ(open({"Box", "Low"}), folders) << "the same packs keep their folders";
        EXPECT_EQ(open({"Box"}), Names{folders[1]});
        EXPECT_FALSE(std::filesystem::exists(folders[0])) << "a pack that is off leaves nothing behind";

        ServerPacks packs;
        packs.AddDirectory("server");
        const auto before = packs.OverlayGeneration();
        packs.SetLocal(folders);
        EXPECT_THAT(packs.Overlays(), ElementsAre(folders[0], folders[1], "server"));
        EXPECT_THAT(packs.Directories(), ElementsAre("server"));
        EXPECT_EQ(packs.OverlayGeneration(), before + 1);
        packs.SetLocal(folders);
        EXPECT_EQ(packs.OverlayGeneration(), before + 1);
    }

    TEST_F(PlayerPack, AddsItsPartsToThePlayerInEveryLook) {
        const std::string root = vanillaPack();
        if (root.empty())
            GTEST_SKIP() << "no vanilla pack";
        writeBox("Box");
        ServerPacks packs;
        const auto folders = open({"Box"});
        packs.SetLocal(folders);
        ui::UiAssets ui;
        ui::McFont font;
        material::Registry materials;
        EntityRenderer renderer{ui, font, BlockRegistry::Instance(), packs, materials};
        EntityAssets& assets = renderer.*reach(Assets{});
        assets.Configure(root);

        const PackOptions pack = Read(kManifest);
        const auto layersOf = [&](bool bedrock, bool inMenu, uint64_t flags = 0) {
            ActivePackSettings active;
            active.Add(pack, choices);
            renderer.SetPackSettings(std::move(active));
            Entity player;
            player.type = "minecraft:player";
            player.runtimeId = 5;
            player.isPlayer = player.onGround = true;
            player.flags = flags;
            EntityRenderer::FrameIn in;
            in.playerModel = PlayerModel::Bedrock;
            in.bedrockAnimations = bedrock;
            in.time = 100;
            in.dt = 0.01f;
            (renderer.*reach(Choose{}))(in);
            View view;
            float scale = 0;
            std::vector<Layer> layers;
            (renderer.*reach(Advance{}))(player, view, in);
            EXPECT_TRUE((renderer.*reach(BuildLayers{}))(player, view, in, layers, scale, inMenu));
            return layers;
        };
        const auto bodies = [&] {
            std::vector<std::vector<glm::mat4>> out;
            for (const bool bedrock : {true, false})
                for (const uint64_t flags : {uint64_t{0}, uint64_t{entity::flag::Sneaking}})
                    out.push_back(layersOf(bedrock, false, flags)[0].bones);
            return out;
        };
        packs.SetLocal({});
        assets.SyncOverlays();
        EXPECT_EQ(layersOf(true, false).size(), 1u);
        const auto alone = bodies();
        EXPECT_GT(distance(alone[2], alone[3]), 0) << "sneaking bends the body";
        packs.SetLocal(folders);
        assets.SyncOverlays();
        const auto dressed = bodies();
        for (size_t i = 0; i < alone.size(); i++)
            EXPECT_EQ(distance(dressed[i], alone[i]), 0) << "the game's own body keeps its pose " << i;
        for (const bool bedrock : {true, false}) {
            SCOPED_TRACE(bedrock ? "Bedrock" : "Java");
            choices.Set(pack, pack.settings[1], 2.0f);
            const auto red = layersOf(bedrock, false);
            ASSERT_EQ(red.size(), 2u) << "one body and one box";
            EXPECT_EQ(red[0].texture, "textures/entity/steve");
            EXPECT_EQ(red[1].texture, "textures/box/red");
            ASSERT_EQ(red[1].bones.size(), 1u);
            EXPECT_NEAR((red[1].bones[0] * glm::vec4(0, 0, 0, 1)).y, 5, 1e-3) << "the clip of the pack runs";
            choices.Set(pack, pack.settings[1], 3.0f);
            const auto blue = layersOf(bedrock, false);
            ASSERT_EQ(blue.size(), 2u);
            EXPECT_EQ(blue[1].texture, "textures/box/blue");
            EXPECT_EQ(layersOf(bedrock, true).size(), 1u) << "no box in a menu";
        }
    }

    // One animation of the pack in place of all those of the player.
    constexpr const char* kMovedPlayer =
        R"json({"format_version": "1.10.0", "minecraft:client_entity": {"description": {
        "identifier": "minecraft:player",
        "materials": {"default": "entity_alphatest"},
        "textures": {"default": "textures/entity/steve"},
        "geometry": {"default": "geometry.humanoid.custom"},
        "scripts": {"scale": "0.9375", "animate": ["root"], "initialize": ["v.lift = 0;"],
                    "pre_animation": ["v.lift = v.lift + 1;", "v.swung = variable.attack_time;"]},
        "animations": {"root": "controller.animation.test.root", "hold": "animation.test.hold",
                       "stand": "animation.test.stand"},
        "render_controllers": [{"controller.render.player.third_person": "!variable.is_first_person"}]}}})json";
    constexpr const char* kMovedRoot = R"json({"format_version": "1.10.0", "animation_controllers": {
        "controller.animation.test.root": {"initial_state": "first", "states": {
            "first": {"animations": ["hold"], "transitions": [{"third": "!variable.is_first_person"}]},
            "third": {"animations": ["stand"]}}}}})json";
    constexpr const char* kMovedClips = R"json({"format_version": "1.8.0", "animations": {
        "animation.test.hold": {"loop": true, "bones": {"root": {"position": [0, 99, 0]}}},
        "animation.test.stand": {"loop": true, "bones": {"root": {"position": [0, 3, 0]},
            "rightarm": {"rotation": ["v.swung * -90", 0, 0]}}}}})json";

    TEST_F(PlayerPack, OfAServerMovesThePlayerItself) {
        const std::string root = vanillaPack();
        if (root.empty())
            GTEST_SKIP() << "no vanilla pack";
        write("Moved/entity/player.entity.json", kMovedPlayer);
        write("Moved/animation_controllers/root.json", kMovedRoot);
        write("Moved/animations/moved.json", kMovedClips);
        write("Same/entity/player.entity.json", file::Read(root + "/entity/player.entity.json"));
        const auto folder = [&](const char* name) {
            return (directory.Path() / "packs" / name).string();
        };
        const auto poses = [&](ServerPacks& packs, PlayerModel model, float attack) {
            ui::UiAssets ui;
            ui::McFont font;
            material::Registry materials;
            EntityRenderer renderer{ui, font, BlockRegistry::Instance(), packs, materials};
            EntityAssets& assets = renderer.*reach(Assets{});
            assets.Configure(root);
            Entity player;
            player.type = "minecraft:player";
            player.runtimeId = 5;
            player.isPlayer = player.isSelf = player.onGround = true;
            EntityRenderer::FrameIn in;
            in.playerModel = model;
            in.bedrockAnimations = model == PlayerModel::Bedrock;
            in.time = 100;
            in.dt = 0.01f;
            in.ownAttackTime = attack;
            (renderer.*reach(Choose{}))(in);
            View view;
            float scale = 0;
            std::vector<Layer> layers;
            (renderer.*reach(Advance{}))(player, view, in);
            EXPECT_TRUE((renderer.*reach(BuildLayers{}))(player, view, in, layers, scale, false));
            return std::pair(assets.PackMovesPlayer(), layers.at(0).bones);
        };
        ServerPacks none, local, same, moved;
        local.SetLocal({folder("Moved")});
        same.AddDirectory(folder("Same"));
        moved.AddDirectory(folder("Moved"));
        const auto game = poses(none, PlayerModel::Bedrock, 0.5f);
        EXPECT_FALSE(game.first);
        const auto copied = poses(same, PlayerModel::Bedrock, 0.5f);
        EXPECT_FALSE(copied.first) << "a copy of the player of the game changes nothing";
        EXPECT_EQ(distance(copied.second, game.second), 0);
        EXPECT_FALSE(poses(local, PlayerModel::Bedrock, 0).first) << "only a server takes the player over";

        const auto still = poses(moved, PlayerModel::Bedrock, 0);
        EXPECT_TRUE(still.first);
        const auto swung = poses(moved, PlayerModel::Bedrock, 0.5f);
        ASSERT_FALSE(still.second.empty());
        ASSERT_EQ(still.second.size(), swung.second.size());
        float highest = -INFINITY;
        for (const auto& bone : still.second)
            highest = std::max(highest, bone[3].y);
        EXPECT_NEAR(highest, 3, 1e-3) << "the first picture already shows the third person";
        EXPECT_GT(distance(still.second, swung.second), 5) << "the scripts of the pack swing the arm";
    }
}

TEST(ActorView, KeepsItsAgeWhileNobodyLooks) {
    if (vanillaPack().empty())
        GTEST_SKIP() << "no vanilla pack";
    Stage stage("player");
    stage.frame(0.05);
    const double born = stage.view.born;
    stage.frame(3);
    EXPECT_EQ(stage.view.born, born);
    stage.frame(-1);
    EXPECT_GT(stage.view.born, born) << "a replay that goes back starts again";
}

TEST_F(PlayerPack, ListsNestedUiFilesForExtraction) {
    write("Nested/manifest.json", kManifest);
    write("Nested/ui/_ui_defs.json", R"({"ui_defs":["ui/toolkit/Widgets.json"]})");
    write("Nested/ui/toolkit/Widgets.json", R"({"namespace":"toolkit"})");
    write("Nested/ui/toolkit/icon.png", "ignored");
    open({"Nested"});
    EXPECT_THAT(images().ListFiles("ui", ".json"), ElementsAre("ui/_ui_defs.json"));
    EXPECT_THAT(images().ListFiles("ui", ".json", true),
                testing::UnorderedElementsAre("ui/_ui_defs.json", "ui/toolkit/Widgets.json"));
    EXPECT_THAT(images().ReadTextLayers("ui/toolkit/Widgets.json"),
                ElementsAre(R"({"namespace":"toolkit"})"));
}
