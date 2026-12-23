#include "client/screen/screens/inventory/InventoryBindings.hpp"
#include "client/systems/text/McFont.hpp"
#include "client/ui/HudData.hpp"
#include "client/ui/SceneEmit.hpp"
#include "client/ui/UiAnimation.hpp"
#include "client/ui/draw/Style.hpp"
#include <iostream>

using namespace perlin;
using namespace perlin::ui;
namespace {
    struct ChestItems : UiData {
        bool Global(const std::string& name, json::Value& out) const override {
            if (ShowSlotHover(name)) {
                out = json::Value(true);
                return true;
            }
            return false;
        }
        int CollectionSize(const std::string& collection) const override {
            return collection == "container_items" ? 2 : 0;
        }
    };
    json::Value Parse(const char* input) {
        json::Value v;
        std::string error;
        if (!json::Value::Parse(input, v, error)) {
            std::cerr << error << '\n';
            std::abort();
        }
        return v;
    }
    bool HasClassAnywhere(const std::vector<SceneNode>& nodes, const char* cls) {
        for (const SceneNode& n : nodes)
            if (draw::HasClass(n, cls) || HasClassAnywhere(n.children, cls))
                return true;
        return false;
    }
    std::optional<SlotRef> PanelSlot(const LNode& n) {
        return n.type == "input_panel" ? std::optional<SlotRef>({SlotPart::Container, n.index})
                                       : std::nullopt;
    }
    SceneHit Slot(int index) {
        return {{}, SlotRef{SlotPart::Container, index}};
    }
#define CHECK(x)                                                                                             \
    do {                                                                                                     \
        if (!(x)) {                                                                                          \
            std::cerr << "FAIL line " << __LINE__ << ": " #x "\n";                                           \
            return 1;                                                                                        \
        }                                                                                                    \
    } while (false)
}

int main() {
    McFont::Instance().UseBuiltin();
    {
        // Opening a container again on its kept layout draws exactly what a new layout would.
        struct Loot : UiData {
            std::vector<std::string> names;
            bool Global(const std::string&, json::Value&) const override {
                return false;
            }
            int CollectionSize(const std::string& collection) const override {
                return collection == "container_items" ? static_cast<int>(names.size()) : 0;
            }
            bool CollectionValue(const std::string&, int index, const std::string& binding,
                                 json::Value& out) const override {
                const auto& name = names[static_cast<size_t>(index)];
                if (binding == "#name")
                    out = json::Value(name);
                else if (binding == "#filled")
                    out = json::Value(!name.empty());
                else
                    return false;
                return true;
            }
        };
        auto library = UiLibrary::WithDocument(nullptr, Parse(R"json({
            "namespace":"test",
            "slot":{"type":"panel","size":[20,20],"controls":[
                {"label":{"type":"label","text":"#name","bindings":[
                    {"binding_name":"#name","binding_type":"collection","binding_collection_name":"container_items",
                     "binding_condition":"once"}]}},
                {"icon":{"type":"image","texture":"textures/icon","size":[16,16],"bindings":[
                    {"binding_name":"#filled","binding_name_override":"#visible","binding_type":"collection",
                     "binding_collection_name":"container_items"}]}}
            ]},
            "screen":{"type":"panel","size":[100,80],"controls":[
                {"fade":{"type":"image","texture":"textures/fade","size":[100,80],"alpha":0,"anims":["@test.fade_in"]}},
                {"slots":{"type":"stack_panel","orientation":"horizontal","size":[60,20],
                    "collection_name":"container_items","controls":[
                        {"a@test.slot":{"collection_index":0}},{"b@test.slot":{"collection_index":1}},
                        {"c@test.slot":{"collection_index":2}}]}}
            ]}
        })json"));
        BuildReport report;
        const auto tree = BuildTree(*library, "test.screen", EngineRootVariables(), report);
        CHECK(tree);
        struct Screen {
            ContainerAnimations animations;
            UiServices services;
            EvaluationCache cache;
            SceneEmitter emitter;
        };
        const auto bind = [](Screen& screen) {
            screen.services.anim = &screen.animations.host;
            screen.services.animDef = [](const std::string&, const std::string&) {
                return Parse(
                    R"({"anim_type":"alpha","from":0,"to":1,"duration":0.2,"play_event":"screen.entrance_push"})");
            };
        };
        const auto draw = [&](Screen& screen, const Loot& loot, ContainerAnimations::Clock::time_point now) {
            screen.animations.Sample(now);
            const auto* root = EvaluateTree(*tree, loot, screen.services, screen.cache, 100, 80);
            return screen.emitter.Emit(*root, 100, 80, EmitLayout::Chest);
        };
        const auto at = [](int ms) {
            return ContainerAnimations::Clock::time_point{} + std::chrono::milliseconds(1'000'000 + ms);
        };
        Loot first, second;
        first.names = {"Bread", "", "Bow"};
        second.names = {"Bread", "Sword", ""};
        Screen kept;
        bind(kept);
        for (int ms = 0; ms <= 400; ms += 50)
            draw(kept, first, at(ms));
        for (const Loot* loot : {&second, &second, &first}) {
            static int open = 1000;
            Screen fresh;
            bind(fresh);
            kept.animations.Restart(at(open));
            for (int ms = 0; ms <= 400; ms += 50) {
                const auto again = draw(kept, *loot, at(open + ms));
                CHECK(again.scene == draw(fresh, *loot, at(open + ms)).scene);
                CHECK(ms > 0 || kept.cache.reusedControls > 0);
            }
            open += 1000;
        }
    }
    {
        // A slot action starts a cursor effect without changing the retained layout.
        auto library = UiLibrary::WithDocument(nullptr, Parse(R"json({
            "namespace":"test",
            "screen":{"type":"panel","size":[100,80],"collection_name":"container_items","controls":[
                {"slot":{"type":"input_panel","collection_index":0,"size":[20,20],"controls":[
                    {"button":{"type":"button","button_mappings":[
                        {"from_button_id":"button.menu_select","to_button_id":"button.container_take_all_place_all","mapping_type":"pressed"},
                        {"from_button_id":"button.menu_secondary_select","to_button_id":"button.container_take_half_place_one","mapping_type":"pressed"}
                    ]}}
                ]}},
                {"ring":{"type":"image","texture":"textures/ring","size":[14,14],"follows_cursor":true,
                    "alpha":0,"anims":["@test.delay"],"animation_reset_name":"button.ring_end"}}
            ]}
        })json"));
        BuildReport report;
        auto tree = BuildTree(*library, "test.screen", EngineRootVariables(), report);
        CHECK(tree);
        ChestItems data;
        AnimHost anim;
        UiServices svc;
        svc.anim = &anim;
        svc.animDef = [](const std::string& ref, const std::string&) {
            if (ref == "@test.delay")
                return Parse(
                    R"({"anim_type":"alpha","from":0,"to":0,"duration":0.001,"play_event":"button.container_take_all_place_all","next":"@test.show"})");
            if (ref == "@test.show")
                return Parse(R"({"anim_type":"alpha","from":1,"to":1,"duration":0.04,"next":"@test.hide"})");
            return Parse(
                R"({"anim_type":"alpha","from":0,"to":0,"duration":0.001,"end_event":"button.ring_end"})");
        };
        EvaluationCache cache;
        SceneEmitter emitter;
        emitter.SetSlotFinder(PanelSlot);
        auto frame = [&](double time, float x, float y) {
            anim.now = time;
            const auto* root = EvaluateTree(*tree, data, svc, cache, 100, 80);
            emitter.SetPointer(x, y);
            return emitter.Emit(*root, 100, 80, EmitLayout::Chest);
        };
        auto ring = [](const SceneDoc& doc) -> const SceneNode* {
            for (const auto& node : doc.scene.nodes)
                if (node.src == "textures/ring")
                    return &node;
            return nullptr;
        };
        CHECK(!ring(frame(1, 50, 40)));
        CHECK(!emitter.PointerMoved(10, 10));
        CHECK(anim.observedEvents.contains("button.container_take_all_place_all"));
        CHECK(emitter.FirePointerAction(&anim, Slot(1), false).empty());
        CHECK(emitter.FirePointerAction(&anim, Slot(0), true) == "button.container_take_half_place_one");
        CHECK(anim.events.contains("button.container_take_half_place_one"));
        CHECK(!ring(frame(2, 50, 40)));
        for (double t : {3., 4.}) {
            anim.now = t;
            CHECK(emitter.FirePointerAction(&anim, Slot(0), false) == "button.container_take_all_place_all");
            auto doc = frame(t + .02, 30, 25);
            CHECK(ring(doc) && ring(doc)->x == 23 && ring(doc)->y == 18);
            CHECK(!draw::ResolveStyle(Theme::Chest, *ring(doc), draw::Style{}, {}, {}).pointer);
            CHECK(emitter.PointerMoved(60, 40));
            doc = frame(t + .03, 60, 40);
            CHECK(ring(doc) && ring(doc)->x == 53 && ring(doc)->y == 33);
            CHECK(!ring(frame(t + .1, 60, 40)));
        }
    }
    {
        auto library = UiLibrary::WithDocument(nullptr, Parse(R"json({
            "namespace":"test",
            "screen":{"type":"panel","size":[100,80],"controls":[
                {"bounds":{"type":"panel","size":[40,30],"controls":[
                    {"follower":{"type":"panel","size":[10,10],"follows_cursor_inside_parent":true,
                        "controls":[{"child":{"type":"image","texture":"textures/probe","size":[6,6]}}]}},
                    {"sibling":{"type":"image","texture":"textures/static","size":[4,4]}}
                ]}}
            ]}
        })json"));
        BuildReport report;
        auto tree = BuildTree(*library, "test.screen", EngineRootVariables(), report);
        CHECK(tree);
        auto root = EvaluateTree(*tree, ChestItems{}, UiServices{}, 100, 80);
        CHECK(root);
        SceneEmitter emitter;
        emitter.SetPointer(-10, 90);
        const auto doc = emitter.Emit(*root, 100, 80, EmitLayout::Chest);
        const auto& nodes = doc.scene.nodes;
        CHECK(nodes.size() >= 2);
        const auto& child = nodes[nodes.size() - 2];
        CHECK(child.src == "textures/probe" && child.x == 32 && child.y == 47);
        CHECK(nodes.back().src == "textures/static" && nodes.back().x == 48 && nodes.back().y == 38);
    }
    {
        // The screen's own backdrop is the only one, as dark as the game draws it.
        auto library = UiLibrary::WithDocument(nullptr, Parse(R"json({
            "namespace":"test",
            "screen":{"type":"panel","size":[100,80],"controls":[
                {"bg_no_safezone_screen_panel":{"type":"image","texture":"textures/ui/screen_background","alpha":0.4}}
            ]}
        })json"));
        BuildReport report;
        auto tree = BuildTree(*library, "test.screen", EngineRootVariables(), report);
        CHECK(tree);
        auto root = EvaluateTree(*tree, ChestItems{}, UiServices{}, 100, 80);
        const auto doc = SceneEmitter{}.Emit(*root, 100, 80, EmitLayout::Chest);
        CHECK(doc.scene.nodes.size() == 1 && doc.scene.nodes.front().src == "textures/ui/screen_background");
        CHECK(!SceneHasId(doc, "dim"));
    }
    {
        // $container_title is the raw container name, so packs can switch layouts on it.
        auto library = UiLibrary::WithDocument(nullptr, Parse(R"json({
            "namespace":"chest",
            "screen":{"type":"panel","controls":[
                {"shop":{"type":"panel","ignored":"(not ($container_title = 'solaris:shop'))"}},
                {"vanilla":{"type":"panel","ignored":"($container_title = 'solaris:shop')"}}
            ]}
        })json"));
        BuildReport report;
        auto shop = BuildTree(*library, "chest.screen", ChestTitleVariables("solaris:shop"), report);
        CHECK(shop && shop->children.size() == 1 && shop->children.front()->name == "shop");
        auto vanilla = BuildTree(*library, "chest.screen", ChestTitleVariables("Large Chest"), report);
        CHECK(vanilla && vanilla->children.size() == 1 && vanilla->children.front()->name == "vanilla");
    }
    {
        // Hover feedback comes from the pack: the hover control, and a tooltip only where it has hover_text.
        auto library = UiLibrary::WithDocument(nullptr, Parse(R"json({
            "namespace":"test",
            "screen":{"type":"panel","size":[60,20],"collection_name":"container_items","controls":[
                {"with_tip@test.slot":{"collection_index":0,"$hover_content":"test.tip"}},
                {"without_tip@test.slot":{"collection_index":1,"offset":[30,0],"$hover_content":"test.border"}},
                {"plain_tip@test.plain_slot":{"collection_index":2,"$hover_content":"test.tip"}},
                {"plain@test.plain_slot":{"collection_index":3,"$hover_content":"test.border"}}
            ]},
            "plain_slot":{"type":"panel","size":[20,20],"controls":[
                {"button":{"type":"button","size":[20,20],"hover_control":"hover","button_mappings":[
                    {"from_button_id":"button.menu_select","to_button_id":"button.container_take_all_place_all","mapping_type":"pressed"}
                ],"controls":[
                    {"hover@$hover_content":{}}
                ]}}
            ]},
            "slot":{"type":"input_panel","size":[20,20],"anchor_from":"top_left","anchor_to":"top_left","controls":[
                {"button":{"type":"button","size":[20,20],"hover_control":"hover","controls":[
                    {"hover@$hover_content":{}}
                ]}}
            ]},
            "tip":{"type":"panel","bindings":[
                {"binding_name":"#show_persistent_bundle_hover_text","binding_name_override":"#visible"}
            ],"controls":[{"text":{"type":"custom","renderer":"hover_text_renderer"}}]},
            "border":{"type":"panel","controls":[{"frame":{"type":"image","size":[20,20]}}]}
        })json"));
        BuildReport report;
        auto tree = BuildTree(*library, "test.screen", EngineRootVariables(), report);
        CHECK(tree);
        ChestItems data;
        AnimHost anim;
        UiServices svc;
        svc.anim = &anim;
        svc.textWidth = [](const std::string& s, float scale, FontKind) {
            return McFont::Instance().Width(s, scale);
        };
        svc.lineHeight = [](float scale, FontKind) {
            return 9 * scale;
        };
        auto layout = EvaluateTree(*tree, data, svc, 60, 20);
        CHECK(layout);
        SceneEmitter emitter;
        emitter.SetSlotFinder(PanelSlot);
        const SceneDoc doc = emitter.Emit(*layout, 60, 20, EmitLayout::Chest);
        CHECK(emitter.SlotShowsHoverText(Slot(0)));
        CHECK(!emitter.SlotShowsHoverText(Slot(1)));
        CHECK(emitter.SlotShowsHoverText(Slot(2)));
        CHECK(!emitter.SlotShowsHoverText(Slot(3)));
        CHECK(emitter.SlotShowsHoverText({"close", {}}));
        CHECK(HasClassAnywhere(doc.scene.nodes, "hv"));
        CHECK(!HasClassAnywhere(doc.scene.nodes, "hl"));
    }
    {
        // A menu can read its page from a marker stack and nest interactive slots under that row.
        auto library = UiLibrary::WithDocument(nullptr, Parse(R"json({
            "namespace":"test",
            "screen":{"type":"panel","collection_name":"container_items","collection_index":46,"controls":[
                {"root":{"type":"input_panel","controls":[
                    {"tile":{"type":"input_panel","collection_index":1,"size":[48,48],"controls":[
                        {"button":{"type":"button","button_mappings":[
                            {"from_button_id":"button.menu_select","to_button_id":"button.drop_all","mapping_type":"pressed"},
                            {"from_button_id":"button.menu_secondary_select","to_button_id":"button.drop_all","mapping_type":"pressed"}
                        ]}}
                    ]}},
                    {"normal":{"type":"input_panel","collection_index":0,"size":[18,18],"controls":[
                        {"button":{"type":"button","button_mappings":[
                            {"from_button_id":"button.menu_select","to_button_id":"button.drop_all","mapping_type":"released"},
                            {"from_button_id":"button.menu_inventory_drop_all","to_button_id":"button.drop_all","mapping_type":"pressed"},
                            {"from_button_id":"button.menu_select","to_button_id":"button.container_take_all_place_all","mapping_type":"pressed"}
                        ]}}
                    ]}}
                ]}}
            ]}
        })json"));
        BuildReport report;
        auto tree = BuildTree(*library, "test.screen", EngineRootVariables(), report);
        CHECK(tree);
        ChestItems data;
        UiServices svc;
        auto layout = EvaluateTree(*tree, data, svc, 120, 80);
        CHECK(layout);
        SceneEmitter emitter;
        emitter.SetSlotFinder(PanelSlot);
        const auto doc = emitter.Emit(*layout, 120, 80, EmitLayout::Chest);
        CHECK(!SceneHasTarget(doc, Slot(46).target));
        CHECK(SceneHasTarget(doc, Slot(1).target) && SceneHasTarget(doc, Slot(0).target));
        CHECK(!emitter.SlotShowsHoverText(Slot(1)));
        AnimHost anim;
        CHECK(emitter.FirePointerAction(&anim, Slot(1), false) == "button.drop_all");
        CHECK(anim.events.contains("button.drop_all"));
        CHECK(emitter.FirePointerAction(nullptr, Slot(1), false) == "button.drop_all");
        CHECK(emitter.FirePointerAction(&anim, Slot(1), true) == "button.drop_all");
        CHECK(emitter.FirePointerAction(&anim, Slot(0), false) == "button.container_take_all_place_all");
        CHECK(anim.events.contains("button.container_take_all_place_all"));
    }
    {
        // Built-in chests also outline empty cells without intercepting clicks.
        SceneNode slot, highlight;
        slot.cls = "slot";
        highlight.cls = "hl";
        const draw::Style parent;
        const std::vector<const SceneNode*> ancestors{&slot};
        CHECK(draw::ResolveStyle(Theme::Chest, highlight, parent, ancestors, {}).hidden);
        const auto hot = draw::ResolveStyle(Theme::Chest, highlight, parent, ancestors, {&slot});
        CHECK(!hot.hidden && !hot.pointer && hot.border == 1 && hot.hasBg);
        CHECK(draw::ResolveStyle(Theme::Inventory, highlight, parent, ancestors, {&slot}).border == 0);
    }
    {
        // A hit on an item or its count includes the slot, but not its sibling button.
        SceneNode slot, button, hover, rest, item;
        slot.cls = "slot";
        button.cls = "bt";
        slot.w = slot.h = button.w = button.h = 18;
        hover.cls = "hv";
        rest.cls = "df";
        const draw::Style parent;
        const std::vector<const SceneNode*> ancestors{&slot, &button};
        const draw::HoverSet overItem{&slot, &item};
        const auto artwork = draw::ResolveStyle(Theme::Chest, hover, parent, ancestors, overItem);
        CHECK(!artwork.hidden && !artwork.pointer);
        CHECK(draw::ResolveStyle(Theme::Chest, rest, parent, ancestors, overItem).hidden);
        CHECK(!draw::ResolveStyle(Theme::Chest, hover, parent, ancestors, {&slot}).hidden);
        CHECK(draw::ResolveStyle(Theme::Chest, hover, parent, ancestors, {}).hidden);
        button.w = 9;
        CHECK(draw::ResolveStyle(Theme::Chest, hover, parent, ancestors, overItem).hidden);
        CHECK(!draw::ResolveStyle(Theme::Chest, rest, parent, ancestors, overItem).hidden);
    }
    {
        // Button states follow the pointer in every theme a JSON UI button can be emitted into.
        SceneNode button, hover, rest;
        button.cls = "bt";
        hover.cls = "hv";
        rest.cls = "df";
        const draw::Style parent;
        const std::vector<const SceneNode*> ancestors{&button};
        const draw::HoverSet away, over{&button};
        for (const Theme theme : {Theme::Chest, Theme::Creative, Theme::Inventory, Theme::Hud}) {
            CHECK(draw::ResolveStyle(theme, hover, parent, ancestors, away).hidden);
            CHECK(!draw::ResolveStyle(theme, hover, parent, ancestors, over).hidden);
            CHECK(!draw::ResolveStyle(theme, rest, parent, ancestors, away).hidden);
            CHECK(draw::ResolveStyle(theme, rest, parent, ancestors, over).hidden);
        }
        // Holding the button swaps the hover artwork for the pressed one.
        SceneNode pressed;
        pressed.cls = "pr";
        hover.cls = "hv up";
        for (const bool held : {false, true}) {
            CHECK(draw::ResolveStyle(Theme::Hud, hover, parent, ancestors, over, held).hidden == held);
            CHECK(draw::ResolveStyle(Theme::Hud, pressed, parent, ancestors, over, held).hidden != held);
            CHECK(draw::ResolveStyle(Theme::Hud, pressed, parent, ancestors, away, held).hidden);
        }
    }
    std::cout << "json chest parity ok\n";
    return 0;
}
