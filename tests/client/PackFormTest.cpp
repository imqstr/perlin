#include "TestEnvironment.hpp"
#include "client/screen/screens/forms/FormScreen.hpp"
#include "util/FileIo.hpp"

#include <gtest/gtest.h>
#include <algorithm>
#include <filesystem>

namespace {
    using namespace perlin;

    constexpr const char* definitions = R"UI({
        "namespace": "server_form",
        "third_party_server_screen": {"type": "screen", "controls": [{"server_form_factory": {"type": "factory",
            "control_ids": {"long_form": "@server_form.menu"}}}]},
        "menu": {"type": "panel", "controls": [
            {"close": {"type": "button", "size": [10, 10], "anchor_from": "top_right", "anchor_to": "top_right",
                "button_mappings": [{"to_button_id": "button.menu_exit", "mapping_type": "pressed"}]}},
            {"help@server_form.help": {}}, {"friends@server_form.friends": {}}, {"shop@server_form.shop": {}}]},
        "titled": {"type": "panel", "$is|default": "", "bindings": [{"binding_name": "#title_text"},
            {"binding_type": "view", "source_property_name": "(#title_text = $is)",
             "target_property_name": "#visible"}]},
        "help@server_form.titled": {"$is": "Help", "controls": [
            {"text": {"type": "label", "text": "Written by the pack", "localize": false}}]},
        "friends@server_form.titled": {"$is": "Friends", "controls": [
            {"search": {"type": "edit_box", "size": [100, 20], "text_control": "typed", "max_length": 4,
                "controls": [{"typed": {"type": "label", "text": "#item_name", "localize": false,
                    "property_bag": {"#property_field": "#item_name"}}}]}},
            {"rows": {"type": "stack_panel", "size": [100, "100%c"], "collection_name": "form_buttons",
                "factory": {"name": "buttons", "control_ids": {"button": "@server_form.friend"}}}}]},
        "row_button": {"type": "button", "size": [100, 20], "button_mappings": [
            {"to_button_id": "button.form_button_click", "mapping_type": "pressed"}]},
        "friend@server_form.row_button": {"bindings": [
            {"binding_type": "collection", "binding_collection_name": "form_buttons",
             "binding_name": "#form_button_text"},
            {"binding_type": "view", "source_control_name": "typed", "source_property_name": "#item_name",
             "target_property_name": "#filter"},
            {"binding_type": "view", "target_property_name": "#visible", "source_property_name":
             "((#filter = '') or not ((#form_button_text - #filter) = #form_button_text))"}]},
        "shop@server_form.titled": {"$is": "Shop", "controls": [
            {"offer@server_form.row_button": {"collection_index": 0, "bindings": [
                {"binding_type": "collection_details", "binding_collection_name": "form_buttons"}],
                "controls": [{"icon": {"type": "custom", "renderer": "inventory_item_renderer", "size": [16, 16],
                    "bindings": [{"binding_type": "collection", "binding_collection_name": "form_buttons",
                        "binding_name": "#form_button_texture"},
                        {"binding_type": "view", "source_property_name": "(('~' + #form_button_texture) - '~')",
                         "target_property_name": "#item_id_aux"}]}}]}}]}
    })UI";

    class PackForm : public testing::Test {
    protected:
        void SetUp() override {
            const auto pack = data.Path() / "pack";
            std::filesystem::create_directories(pack / "ui");
            ASSERT_TRUE(file::Write(pack / "ui" / "server_form.json", definitions));
            ui.Warm({pack.string()});
            ASSERT_TRUE(ui.WaitReady(10000)) << ui.Problem();
        }

        void Open(const char* title, std::vector<ui::FormButton> buttons) {
            form = {};
            form.title = title;
            form.buttons = std::move(buttons);
            ui.BeginForm();
        }
        bool Build() {
            float content = 0, view = 0;
            return ui.Build(form, 320, 180, 0, scene, content, view);
        }

        test::TempDataDir data;
        ui::FormUi ui;
        ui::FormModel form;
        ui::SceneDoc scene;
    };

    std::string WidgetIn(const std::vector<ui::SceneNode>& nodes) {
        for (const auto& node : nodes) {
            if (node.id.starts_with("widget:")) {
                return node.id;
            }
            if (auto found = WidgetIn(node.children); !found.empty()) {
                return found;
            }
        }
        return {};
    }

    const ui::SceneNode* ItemIn(const std::vector<ui::SceneNode>& nodes) {
        for (const auto& node : nodes) {
            if (node.kind == ui::SceneNode::Item) {
                return &node;
            }
            if (const auto* found = ItemIn(node.children)) {
                return found;
            }
        }
        return nullptr;
    }
}

TEST_F(PackForm, ShowsAPageThatReplacesTheButtons) {
    Open("Help", {{"Accept"}});
    EXPECT_TRUE(Build()) << ui.Problem();
    EXPECT_FALSE(ui::SceneHasId(scene, "fb:", true));
}

TEST_F(PackForm, FiltersItsRowsWithTheTypedText) {
    Open("Friends", {{"Alex"}, {"Noor"}});
    ASSERT_TRUE(Build()) << ui.Problem();
    EXPECT_TRUE(ui::SceneHasId(scene, "fb:0"));
    EXPECT_TRUE(ui::SceneHasId(scene, "fb:1"));

    ASSERT_TRUE(ui.PressWidget(WidgetIn(scene.scene.nodes)));
    for (const char c : {'N', 'o', 'o', 'r', 'x'}) {
        InputManager::Typed typed;
        typed.character = true;
        typed.key = c;
        EXPECT_TRUE(ui.Type(typed));
    }
    ASSERT_TRUE(Build());
    EXPECT_FALSE(ui::SceneHasId(scene, "fb:0"));
    EXPECT_TRUE(ui::SceneHasId(scene, "fb:1")) << "the box takes four characters";

    EXPECT_TRUE(ui.StopEditing());
    EXPECT_FALSE(ui.Type({})) << "a box without the keyboard types nothing";
    Open("Friends", {{"Alex"}, {"Noor"}});
    ASSERT_TRUE(Build());
    EXPECT_TRUE(ui::SceneHasId(scene, "fb:0")) << "the next form starts with an empty box";
}

TEST_F(PackForm, DrawsTheItemBehindANumber) {
    constexpr int emerald = 512, data = 3;
    Open("Shop",
         {{"Buy", "path", std::to_string(emerald * 65536 + data)}, {"Picture", "path", "textures/a"}});
    int lookups = 0;
    ui::NameFormItems(form, [&](int id) {
        ++lookups;
        return id == emerald ? std::string("minecraft:emerald") : std::string();
    });
    EXPECT_EQ(lookups, 1) << "only numbers are items";
    ASSERT_TRUE(Build()) << ui.Problem();
    const auto* item = ItemIn(scene.scene.nodes);
    ASSERT_NE(item, nullptr);
    EXPECT_EQ(item->key, "minecraft:emerald;3");
}
