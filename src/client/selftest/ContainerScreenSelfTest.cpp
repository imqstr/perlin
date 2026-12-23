#include "client/screen/screens/inventory/ChestScreen.hpp"
#include "client/selftest/Check.hpp"
#include "client/selftest/SelfTestGlobals.hpp"
#include "client/selftest/SelfTests.hpp"
#include "client/selftest/TestEnvironment.hpp"

#include <algorithm>
#include <chrono>
#include <fstream>
#include <thread>

namespace {
    using namespace perlin;

    const ui::SceneNode* Find(const std::vector<ui::SceneNode>& nodes, auto&& match) {
        for (const auto& node : nodes) {
            if (match(node))
                return &node;
            if (const auto* found = Find(node.children, match))
                return found;
        }
        return nullptr;
    }

    // One pack replacing the player's inventory and the chest, as servers do.
    struct Rig {
        explicit Rig(const std::filesystem::path& pack) : chest(selftest::G().uiAssets) {
            view.chestRows = 3;
            view.chestSlotCount = 27;
            view.chestItems.resize(27);
            chest.Warm({pack.string()});
            for (int i = 0; i < 400 && !chest.Ready(); ++i)
                std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }

        bool Build(const std::string& screen) {
            float panel[4]{};
            return chest.Build(view, screen, 320, 240, scene, panel);
        }
        bool Draws(const std::string& texture) const {
            return Find(scene.scene.nodes, [&](const auto& node) {
                return node.src == texture;
            });
        }
        bool ShowsPlayer(const std::string& cls) const {
            return Find(scene.scene.nodes, [&](const auto& node) {
                return node.cls == cls;
            });
        }
        float Top(const std::string& texture) const {
            float top = 0;
            Find(scene.scene.nodes, [&](const auto& node) {
                top = node.src == texture ? node.y : top;
                return node.src == texture;
            });
            return top;
        }
        std::string WidgetEndingWith(const std::string& name) const {
            const auto* node = Find(scene.scene.nodes, [&](const auto& candidate) {
                return candidate.id.starts_with("widget:") && candidate.id.ends_with(name);
            });
            return node ? node->id : std::string();
        }

        ui::ChestUi chest;
        ui::InventoryView view;
        ui::SceneDoc scene;
    };

    void WritePack(const std::filesystem::path& pack) {
        std::filesystem::create_directories(pack / "ui");
        std::ofstream(pack / "ui" / "_ui_defs.json")
            << R"({"ui_defs":["ui/chest_screen.json","ui/inventory_screen.json"]})";
        std::ofstream(pack / "ui" / "inventory_screen.json") << R"json({
            "namespace": "crafting",
            "inventory_screen": {"type":"panel", "controls":[
                {"slot@crafting.slot":{"$items":"hotbar_items"}},
                {"output@crafting.slot":{"$items":"crafting_output_items","$pressed":"button.try_menu_exit"}},
                {"helmet@crafting.slot":{"$items":"armor_items"}}
            ]},
            "slot": {"type":"input_panel", "size":[18,18], "collection_name":"$items", "collection_index":0,
                "$pressed|default":"button.container_take_all_place_all",
                "controls":[
                {"cell":{"type":"image","texture":"textures/cell","bindings":[
                    {"binding_type":"collection","binding_collection_name":"$items",
                        "binding_name":"#container_item_background","binding_name_override":"#kind"},
                    {"binding_type":"view","source_property_name":"(#kind = 0)","target_property_name":"#visible"}]}},
                {"outline":{"type":"image","texture":"textures/outline","bindings":[
                    {"binding_type":"collection","binding_collection_name":"$items",
                        "binding_name":"#empty_armor_image_visible","binding_name_override":"#visible"}]}},
                {"button":{"type":"button","button_mappings":[
                    {"from_button_id":"button.menu_select","to_button_id":"$pressed","mapping_type":"pressed"}]}}
            ]}
        })json";
        std::ofstream(pack / "ui" / "chest_screen.json") << R"json({
            "namespace": "chest",
            "small_chest_screen": {"type":"panel", "controls":[
                {"close":{"type":"button","size":[20,20],"button_mappings":[
                    {"from_button_id":"button.menu_select","to_button_id":"button.menu_exit","mapping_type":"pressed"}]}},
                {"rotate":{"type":"toggle","size":[20,20],"toggle_default_state":false,
                    "property_bag":{"#toggle_state":true},
                    "checked_control":"on","unchecked_control":"off","controls":[
                        {"on":{"type":"image","texture":"textures/on"}},
                        {"off":{"type":"image","texture":"textures/off"}}]}},
                {"spinning":{"type":"custom","renderer":"paper_doll_renderer","rotation":"auto","size":[20,20],"bindings":[
                    {"binding_type":"view","source_control_name":"rotate","source_property_name":"(not #toggle_state)",
                        "target_property_name":"#visible"}]}},
                {"dragged":{"type":"custom","renderer":"paper_doll_renderer","rotation":"gesture_x","size":[20,20],"bindings":[
                    {"binding_type":"view","source_control_name":"rotate","source_property_name":"#toggle_state",
                        "target_property_name":"#visible"}]}},
                {"search":{"type":"edit_box","size":[60,12],"text_control":"query","max_length":8,"controls":[
                    {"query":{"type":"label","text":"#item_name","property_bag":{"#item_name":""}}}]}},
                {"found":{"type":"image","texture":"textures/found","size":[8,8],"bindings":[
                    {"binding_type":"view","source_control_name":"query","source_property_name":"(#item_name = 'cape')",
                        "target_property_name":"#visible"}]}},
                {"left@chest.list":{"anchor_from":"top_left","anchor_to":"top_left","$row":"textures/left"}},
                {"right@chest.list":{"anchor_from":"top_right","anchor_to":"top_right","$row":"textures/right"}}
            ]},
            "list": {"type":"scroll_view","size":[100,100],"scroll_speed":10,"scroll_view_port":"port",
                "scroll_content":"rows","controls":[
                {"port":{"type":"panel","controls":[
                    {"rows":{"type":"panel","size":[100,300],"anchor_from":"top_left","anchor_to":"top_left","controls":[
                        {"row":{"type":"image","texture":"$row","size":[90,300]}}]}}]}}
            ]},
            "large_chest_screen@chest.small_chest_screen": {}
        })json";
    }
}

namespace perlin::selftest {
    int ContainerScreen() {
        Checker t("container_screen_test");
        TempDataDir data;
        const auto pack = data.Path() / "container_pack";
        WritePack(pack);
        Rig r(pack);

        t.Check(r.chest.Ready() && r.Build("crafting.inventory_screen"), "a pack's inventory builds");
        t.Check(ui::SceneHasId(r.scene, "s0") && ui::SceneHasId(r.scene, "co") &&
                    ui::SceneHasId(r.scene, "a0"),
                "every slot keeps its own click target");
        t.Check(!ui::SceneHasId(r.scene, "jb:", true), "a slot's button acts on that slot");
        t.Check(r.Draws("textures/cell"), "plain slots draw their background");
        t.Check(r.Draws("textures/outline"), "an empty armor slot draws its outline");

        t.Check(r.Build("small_chest_screen"), "a menu without items stays open on the pack's layout");
        t.Check(r.Draws("textures/off") && !r.Draws("textures/on"), "a toggle starts from its default state");
        for (int opening = 0; opening < 2; ++opening) {
            r.chest.ResetInteraction();
            r.Build("small_chest_screen");
            t.Check(r.Draws("textures/off") && !r.Draws("textures/found"), "opening resets the menu");
            t.Check(r.ShowsPlayer("player doll"), "the player preview spins at first");
            t.Check(r.chest.PressWidget(r.WidgetEndingWith("/rotate")) && r.Build("small_chest_screen") &&
                        r.Draws("textures/on"),
                    "one click turns a toggle on");
            t.Check(r.ShowsPlayer("player drag") && !r.ShowsPlayer("player doll"),
                    "the toggle hands the preview over to the pointer");
            t.Check(r.chest.PressWidget(r.WidgetEndingWith("/search")) && r.chest.Editing(),
                    "clicking a text box starts typing");
            r.chest.EditedText() = "cape";
            r.chest.ApplyEdit();
            r.Build("small_chest_screen");
            t.Check(r.Draws("textures/found"), "typed text reaches the pack's filter");
            t.Check(!r.chest.PressWidget("k0") && !r.chest.Editing(), "clicking elsewhere stops typing");
        }

        const float top = r.Top("textures/left");
        r.chest.Scroll(-2, 20, 20);
        r.Build("small_chest_screen");
        t.Check(r.Top("textures/left") == top - 20 && r.Top("textures/right") == top,
                "the wheel scrolls only the list under the pointer");
        r.chest.Scroll(-1, 300, 20);
        r.Build("small_chest_screen");
        t.Check(r.Top("textures/left") == top - 20 && r.Top("textures/right") == top - 10,
                "each list keeps its own position");
        return t.Finish();
    }
}
