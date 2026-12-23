#include "client/screen/screens/inventory/ChestScreen.hpp"
#include "client/screen/screens/inventory/InventoryPointer.hpp"
#include "client/screen/screens/inventory/windows/InventoryWindow.hpp"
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
            view.chestItems.resize(27);
            chest.Warm({pack.string()});
            for (int i = 0; i < 400 && !chest.Ready(); ++i)
                std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }

        bool Build(const std::string& screen) {
            float panel[4]{};
            return chest.Build(view, screen, {}, 320, 240, scene, panel);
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

namespace {
    bool Shows(const ui::InventoryView& view, const ui::SceneTarget& target) {
        return ui::SceneHasTarget(ui::BuildInventoryScreen(view, {}, 640, 480), target);
    }

    void CheckWindowKinds(selftest::Checker& t) {
        using ui::ControlKind, ui::ControlRef, ui::SlotPart, ui::SlotRef;
        struct Kind {
            const char* name;
            const ui::InventoryWindow& window;
            int slots; // in the container
            bool book = false;
        };
        const Kind kinds[] = {{"player", ui::playerWindow, 0, true},
                              {"workbench", ui::workbenchWindow, 0, true},
                              {"chest", ui::chestWindow, 27},
                              {"furnace", ui::furnaceWindow, 3},
                              {"horse", ui::horseWindow, 0},
                              {"hopper", ui::hopperWindow, 5},
                              {"dispenser", ui::dispenserWindow, 9},
                              {"brewing", ui::brewingWindow, 5},
                              {"brewing without fuel", ui::brewingWindowWithoutFuel, 4},
                              {"enchanting", ui::enchantingWindow, 2},
                              {"anvil", ui::anvilWindow, 3},
                              {"beacon", ui::beaconWindow, 1},
                              {"villager", ui::villagerWindow, 3},
                              {"loom", *ui::WorkstationWindow(java::WindowKind::Loom), 4}};
        for (const auto& kind : kinds) {
            ui::InventoryView view;
            view.window = &kind.window;
            view.chestRows = 3;
            view.chestItems.resize(27);
            const std::string name = std::string(kind.name) + " window ";
            t.Check(Shows(view, SlotRef{SlotPart::Inventory, 0}) &&
                        Shows(view, SlotRef{SlotPart::Inventory, 35}),
                    (name + "shows the player's items").c_str());
            t.Check((kind.slots == 0 || Shows(view, SlotRef{SlotPart::Container, kind.slots - 1})) &&
                        !Shows(view, SlotRef{SlotPart::Container, kind.slots}),
                    (name + "shows exactly its own slots").c_str());
            t.Check(Shows(view, ControlRef{ControlKind::RecipeBook}) == kind.book,
                    (name + "offers the recipe book only next to a crafting grid").c_str());
        }
        ui::InventoryView player;
        t.Check(Shows(player, SlotRef{SlotPart::Offhand}), "the player's window has an offhand slot");
        player.window = &ui::playerWindowWithoutOffhand;
        t.Check(!Shows(player, SlotRef{SlotPart::Offhand}), "1.8.9 has no offhand slot");
        ui::InventoryView lectern;
        lectern.window = ui::WorkstationWindow(java::WindowKind::Lectern);
        t.Check(!Shows(lectern, SlotRef{SlotPart::Inventory, 0}), "a lectern only shows its book");

        t.Check(ui::horseWindow.PackSlot("container_items", 0) == SlotRef{SlotPart::Horse, 2} &&
                    ui::workbenchWindow.PackSlot("crafting_input_items", 8) ==
                        SlotRef{SlotPart::Workbench, 8} &&
                    ui::smokerWindow.PackSlot("smoker_fuel_items", 0) == SlotRef{SlotPart::Container, 1} &&
                    !ui::chestWindow.PackSlot("smoker_fuel_items", 0),
                "each window maps a pack's collections to its own slots");
    }

    void CheckRedraws(selftest::Checker& t) {
        ui::InventoryView drawn;
        drawn.slots[4] = {.name = "minecraft:stone", .count = 3};
        drawn.furnace = {.cook = 0.50f, .burn = 0.50f};
        auto next = drawn;
        t.Check(next == drawn, "an unchanged window is not drawn again");
        next.furnace.cook = 0.51f;
        t.Check(next == drawn, "progress of less than one pixel is not drawn");
        next.furnace.cook = 0.60f;
        t.Check(next != drawn, "visible progress is drawn");
        next = drawn;
        next.slots[4].lore = {"new"};
        t.Check(next != drawn, "a changed description is drawn");
        next = drawn;
        next.java.anvilCost = 5;
        t.Check(next != drawn, "a changed anvil cost is drawn");
    }

    void CheckDrag(selftest::Checker& t) {
        screen::SlotDrag drag;
        const ui::SlotRef first{ui::SlotPart::Inventory, 4}, second{ui::SlotPart::Container, 4};
        drag.Start(true, first);
        drag.Visit(first);
        t.Check(drag.Active() && drag.slots.size() == 1, "a drag visits a slot once");
        drag.Visit(second);
        t.Check(drag.slots.size() == 2, "the same index in another part is another slot");
        drag.Cancel();
        t.Check(!drag.Active() && drag.slots.empty(), "a cancelled drag forgets its slots");
    }
}

namespace perlin::selftest {
    int ContainerScreen() {
        Checker t("container_screen_test");
        CheckWindowKinds(t);
        CheckRedraws(t);
        CheckDrag(t);
        TempDataDir data;
        const auto pack = data.Path() / "container_pack";
        WritePack(pack);
        Rig r(pack);

        t.Check(r.chest.Ready() && r.Build("crafting.inventory_screen"), "a pack's inventory builds");
        t.Check(ui::SceneHasTarget(r.scene, ui::SlotRef{ui::SlotPart::Inventory}) &&
                    ui::SceneHasTarget(r.scene, ui::SlotRef{ui::SlotPart::Output}) &&
                    ui::SceneHasTarget(r.scene, ui::SlotRef{ui::SlotPart::Armor}),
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
            t.Check(!r.chest.PressWidget({}) && !r.chest.Editing(), "clicking elsewhere stops typing");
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
