#include "client/ui/SceneEmit.hpp"
#include "client/ui/FormRoutes.hpp"
#include "client/ui/HudData.hpp"
#include "client/systems/text/McFont.hpp"
#include <iostream>

using namespace perlin;
using namespace perlin::ui;
namespace {
    struct Data : UiData {
        bool Global(const std::string&, json::Value&) const override {
            return false;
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
    std::unique_ptr<Node> Make(const char* name, const char* type, const char* props) {
        auto n = std::make_unique<Node>();
        n->name = n->path = name;
        n->ns = "test";
        n->type = type;
        n->props = Parse(props);
        return n;
    }
    std::unique_ptr<Node> Button() {
        auto button = Make(
            "button", "button",
            R"({"size":[80,20],"collection_name":"form_buttons","collection_index":0,"button_mappings":[{"to_button_id":"button.form_button_click","mapping_type":"pressed"}]})");
        button->children.push_back(Make("text", "label", R"({"size":[80,20],"text":"Default Settings"})"));
        return button;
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
        auto root = Make("root", "panel", "{}");
        auto panel = Make("route", "panel", R"({"visible":false,"enabled":false})");
        panel->bindings.push_back(Parse(R"({"binding_name":"#title_text"})"));
        panel->bindings.push_back(Parse(
            R"json({"binding_type":"view","source_property_name":"(#title_text = 'show')","target_property_name":"#visible"})json"));
        panel->bindings.push_back(Parse(
            R"json({"binding_type":"view","source_property_name":"(#title_text = 'show')","target_property_name":"#enabled"})json"));
        panel->children.push_back(Button());
        root->children.push_back(std::move(panel));
        PrepareFormRoutes(*root);
        CHECK(root->children[0]->deferDisabledPanel);
        // The title can also come straight from the form factory, without a binding of its own.
        root->children[0]->bindings.erase(root->children[0]->bindings.begin());
        PrepareFormRoutes(*root);
        CHECK(root->children[0]->deferDisabledPanel);
        auto observer = Make("observer", "panel", "{}");
        observer->bindings.push_back(Parse(
            R"({"source_control_name":"button","source_property_name":"#enabled","target_property_name":"#visible"})"));
        root->children.push_back(std::move(observer));
        PrepareFormRoutes(*root);
        CHECK(!root->children[0]->deferDisabledPanel);
    }
    {
        SceneDoc cards;
        const std::vector<FormButton> rows{{.text = "24 party size\n+4 clan capacity"},
                                           {.text = "32 party size\n+5 clan capacity"}};
        for (const FormButton& row : rows) {
            SceneNode label;
            label.kind = SceneNode::Text;
            label.runs = ParseFormatLines(row.text, "");
            cards.scene.nodes.push_back(std::move(label));
        }
        CHECK(!FormRowsAreInformational(cards, rows));
        SceneNode close;
        close.id = "close";
        cards.scene.nodes.push_back(std::move(close));
        CHECK(FormRowsAreInformational(cards, rows));
        cards.scene.nodes[1].runs = ParseFormatLines("32 party size", "");
        CHECK(!FormRowsAreInformational(cards, rows));
    }
    Data data;
    AnimHost anim;
    UiServices svc;
    svc.anim = &anim;
    svc.textWidth = [](const std::string& s, float scale, FontKind) {
        return McFont::Instance().Width(s, scale);
    };
    svc.lineHeight = [](float scale, FontKind) {
        return 9 * scale;
    };
    svc.animDef = [](const std::string& ref, const std::string&) {
        if (ref == "@test.delay")
            return Parse(R"({"anim_type":"alpha","duration":0.05,"from":0,"to":0,"next":"@test.fade"})");
        if (ref == "@test.fade")
            return Parse(R"({"anim_type":"alpha","duration":0.25,"from":0,"to":1})");
        if (ref == "@test.decor")
            return Parse(R"({"anim_type":"flip_book","fps":10,"frame_count":8,"looping":true})");
        if (ref == "@test.enter")
            return Parse(R"({"anim_type":"wait","duration":0.2,"play_event":"screen.entrance_push"})");
        if (ref == "@test.wait")
            return Parse(R"({"anim_type":"wait","duration":0.05,"next":"@test.fade"})");
        if (ref == "@test.fade_then_loop")
            return Parse(R"({"anim_type":"alpha","duration":0.25,"from":0,"to":1,"next":"@test.decor"})");
        return json::Value{};
    };

    {
        // A transparent loading overlay must not keep an otherwise idle screen ticking.
        auto library = UiLibrary::WithDocument(nullptr, Parse(R"({
            "namespace":"test",
            "screen":{"type":"panel","$use_loading_bars|default":true,"controls":[
                {"loading":{"type":"panel","visible":"$use_loading_bars","alpha":0,
                    "propagate_alpha":true,"controls":[
                        {"bars":{"type":"image","anims":["@test.decor"]}}
                    ]}}
            ]}
        })"));
        auto vars = EngineRootVariables();
        BuildReport report;
        auto idle = BuildTree(*library, "test.screen", vars, report);
        CHECK(idle);
        auto result = perlin::ui::EvaluateTree(*idle, data, svc, 320, 240);
        anim.now = 0.1;
        result = perlin::ui::EvaluateTree(*idle, data, svc, 320, 240);
        CHECK(result && !anim.animating);
        vars["$use_loading_bars"] = json::Value(true);
        auto active = BuildTree(*library, "test.screen", vars, report);
        CHECK(active);
        anim = {};
        result = perlin::ui::EvaluateTree(*active, data, svc, 320, 240);
        anim.now = 0.1;
        result = perlin::ui::EvaluateTree(*active, data, svc, 320, 240);
        CHECK(result && anim.animating);
        anim = {};
    }
    {
        // The form factory supplies the title. Only the matching selector should expand.
        auto library = UiLibrary::WithDocument(nullptr, Parse(R"json({
            "namespace":"test",
            "screen":{"type":"panel","controls":[{"slot@test.selector":{}}]},
            "selector":{"type":"collection_panel","visible":false,"enabled":false,
                "collection_name":"menus","property_bag":{"#collection_length":["item"],"#title_text":"other"},
                "factory":{"name":"menus","control_ids":{"item":"@test.menu"}},
                "bindings":[
                    {"binding_type":"view","source_property_name":"(#title_text = 'market')","target_property_name":"#visible"},
                    {"binding_type":"view","source_property_name":"(#title_text = 'market')","target_property_name":"#enabled"}
                ]},
            "menu":{"type":"panel","controls":[{"price":{"type":"label","text":"Price"}}]}
        })json"));
        BuildReport report;
        auto screen = BuildTree(*library, "test.screen", EngineRootVariables(), report);
        CHECK(screen && screen->children.size() == 1);
        auto& slot = *screen->children.front();
        PrepareFormRoutes(*screen);
        CHECK(slot.deferDisabledPanel);
        auto hidden = perlin::ui::EvaluateTree(*screen, data, svc, 320, 240);
        CHECK(hidden && hidden->kids.size() == 1 && hidden->kids.front()->kids.empty());
        slot.props.Set("property_bag", Parse(R"({"#collection_length":["item"],"#title_text":"market"})"));
        auto active = perlin::ui::EvaluateTree(*screen, data, svc, 320, 240);
        CHECK(active && active->kids.size() == 1 && active->kids.front()->kids.size() == 1);
        auto observer = Make("observer", "panel", "{}");
        observer->bindings.push_back(Parse(
            R"({"source_control_name":"price","source_property_name":"#text","target_property_name":"#text"})"));
        screen->children.push_back(std::move(observer));
        PrepareFormRoutes(*screen);
        CHECK(!slot.deferDisabledPanel);
        auto deferred = BuildTree(*library, "test.screen", EngineRootVariables(), report, true);
        CHECK(deferred && deferred->children.size() == 1);
        PrepareFormRoutes(*deferred);
        CHECK(deferred->children.front()->deferDisabledPanel);
        deferred->children.push_back(std::move(screen->children.back()));
        PrepareFormRoutes(*deferred);
        CHECK(!deferred->children.front()->deferDisabledPanel);
        anim = {};
    }
    {
        // One panel hosts a selector per kind of form, each reading the title through a sibling.
        // Hidden kinds must stay empty, or every open form evaluates all of them.
        auto library = UiLibrary::WithDocument(nullptr, Parse(R"json({
            "namespace":"test",
            "screen":{"type":"panel","controls":[{"forms":{"type":"panel","controls":[
                {"form_title":{"type":"panel","property_bag":{"#t":"grid"}}},
                {"list@test.kind":{"$kind":"(#t = 'list')","$entry":{"form":"@test.list_form"}}},
                {"grid@test.kind":{"$kind":"(#t = 'grid')","$entry":{"form":"@test.grid_form"}}},
                {"tab":{"type":"collection_panel","visible":false,"enabled":false,"collection_name":"tab",
                    "property_bag":{"#collection_length":["form"]},
                    "factory":{"name":"tab","control_ids":{"form":"@test.list_form"}},
                    "bindings":[{"binding_type":"view","source_control_name":"form_title",
                        "source_property_name":"(#t = 'tab')","target_property_name":"#visible"}]}}
            ]}}]},
            "kind":{"type":"collection_panel","visible":false,"enabled":false,"collection_name":"kind",
                "property_bag":{"#collection_length":["form"]},
                "factory":{"name":"kind","control_ids":"$entry"},
                "bindings":[
                    {"binding_type":"view","source_control_name":"form_title","source_property_name":"#t","target_property_name":"#t"},
                    {"binding_type":"view","source_property_name":"$kind","target_property_name":"#visible"},
                    {"binding_type":"view","source_property_name":"$kind","target_property_name":"#enabled"},
                    {"binding_name":"#poll","binding_name_override":"#collection_length"}
                ]},
            "list_form":{"type":"panel","controls":[{"row":{"type":"label","text":"List"}}]},
            "grid_form":{"type":"panel","controls":[{"cell":{"type":"label","text":"Grid"}}]}
        })json"));
        BuildReport report;
        auto screen = BuildTree(*library, "test.screen", EngineRootVariables(), report, true);
        CHECK(screen && screen->children.size() == 1 && screen->children.front()->children.size() == 4);
        auto& kinds = screen->children.front()->children;
        PrepareFormRoutes(*screen);
        CHECK(!kinds[0]->deferDisabledPanel && kinds[1]->deferDisabledPanel && kinds[2]->deferDisabledPanel);
        CHECK(!kinds[3]->deferDisabledPanel); // nothing says when the game fills this one
        int compiled = 0;
        auto services = svc;
        services.factoryTemplate = [&](DeferredFactory& factory) {
            ++compiled;
            return CompileFactory(*library, factory, report);
        };
        EvaluationCache cache;
        const auto sizes = [&] {
            const auto* layout = EvaluateTree(*screen, data, services, cache, 320, 240);
            std::vector<size_t> out;
            for (const auto& kind : layout->kids.front()->kids)
                out.push_back(kind->kids.size());
            return out;
        };
        CHECK((sizes() == std::vector<size_t>{0, 0, 1, 1}) && compiled == 2);
        CHECK((sizes() == std::vector<size_t>{0, 0, 1, 1})); // the hidden kind is reused empty
        kinds[0]->props.Set("property_bag", Parse(R"({"#t":"list"})"));
        cache.Reset();
        CHECK((sizes() == std::vector<size_t>{0, 1, 0, 1}));
        // A control outside reads a name that only an entry can hold.
        auto observer = Make("observer", "panel", "{}");
        observer->bindings.push_back(Parse(
            R"({"source_control_name":"row","source_property_name":"#text","target_property_name":"#text"})"));
        screen->children.push_back(std::move(observer));
        auto again = BuildTree(*library, "test.screen", EngineRootVariables(), report, true);
        again->children.push_back(std::move(screen->children.back()));
        PrepareFormRoutes(*again);
        CHECK(!again->children.front()->children[1]->deferDisabledPanel);
        anim = {};
    }
    SceneEmitter emitter;
    {
        auto library = UiLibrary::WithDocument(nullptr, Parse(R"({
            "namespace":"test",
            "cards":{"type":"panel","size":[160,80],"controls":[
                {"kit":{"type":"toggle","size":[60,40],"toggle_name":"kits","radio_toggle_group":true,
                    "toggle_group_forced_index":3,"toggle_group_default_selected":0}},
                {"pane":{"type":"button","size":[80,20],"collection_name":"form_buttons","collection_index":0,
                    "button_mappings":[{"to_button_id":"button.form_button_click","mapping_type":"pressed"}],
                    "bindings":[{"binding_type":"view","source_control_name":"kit",
                        "source_property_name":"#toggle_state","target_property_name":"#visible"}]}}
            ]}
        })"));
        auto vars = EngineRootVariables();
        BuildReport report;
        auto root = BuildTree(*library, "test.cards", vars, report);
        CHECK(root);
        std::unordered_map<std::string, int> selection;
        auto services = svc;
        services.radioSelection = &selection;
        EvaluationCache cache;
        const auto build = [&] {
            auto* layout = EvaluateTree(*root, data, services, cache, 160, 80);
            return emitter.Emit(*layout, 160, 80, EmitLayout::Screen);
        };
        const auto initial = build();
        CHECK(SceneHasId(initial, "radio:3:kits") && !SceneHasId(initial, "fb:0"));
        CHECK(!SelectRadio("fb:0", selection) && !SelectRadio("radio:-1:kits", selection));
        CHECK(SelectRadio("radio:3:kits", selection));
        CHECK(SceneHasId(build(), "fb:0"));
        selection.clear();
        CHECK(!SceneHasId(build(), "fb:0"));
    }
    for (const int row : {0, 1}) {
        auto window = Make("window", "panel", R"({"size":[100,9],"clips_children":true})");
        const auto props =
            std::string(
                R"({"font_type":"smooth","text":"First\nSecond","size":[90,38],"line_padding":10,"anchor_from":"top_left","anchor_to":"top_left","offset":[0,)") +
            std::to_string(-5 - 20 * row) + "]}";
        window->children.push_back(Make("caption", "label", props.c_str()));
        auto layout = EvaluateTree(*window, data, svc, 100, 9);
        CHECK(layout);
        auto doc = emitter.Emit(*layout, 100, 9, EmitLayout::Screen);
        CHECK(doc.scene.nodes.size() == 1 && doc.scene.nodes.front().children.size() == 1);
        const auto& text = doc.scene.nodes.front().children.front();
        const float y = text.y + row * text.lineHeight;
        CHECK(y >= 0 && y + 8 <= 9);
    }
    {
        auto view = Make("view", "scroll_view", R"({"size":[120,100],"scroll_content":"paper"})");
        auto stack = Make(
            "paper", "stack_panel",
            R"({"anchor_from":"top_left","anchor_to":"top_left","size":[100,2000],"orientation":"vertical"})");
        for (int i = 0; i < 100; i++) {
            auto button = Button();
            button->path = button->name = "row" + std::to_string(i);
            button->props.Set("collection_index", json::Value(i));
            stack->children.push_back(std::move(button));
        }
        view->children.push_back(std::move(stack));
        view->children.push_back(Make("scrollbar_track", "scroll_track", R"({"size":[6,100]})"));
        view->children.push_back(
            Make("scrollbar_box", "scrollbar_box", R"({"size":[6,20],"draggable":"vertical"})"));
        UiServices scrolling;
        scrolling.textWidth = svc.textWidth;
        scrolling.lineHeight = svc.lineHeight;
        auto frozen = EvaluateTree(*view, data, scrolling, 120, 100);
        CHECK(frozen && frozen->scrollRange == 1900);
        SceneEmitter fast, reference;
        fast.IndexScroll(*frozen);
        const auto visible = [](const SceneDoc& doc) {
            std::vector<std::pair<std::string, float>> buttons;
            const auto walk = [&](auto& self, const auto& nodes, float y) -> void {
                for (const auto& n : nodes) {
                    const float top = y + n.y;
                    if (n.id.starts_with("fb:") && top < 100 && top + n.h > 0)
                        buttons.emplace_back(n.id, top);
                    self(self, n.children, top);
                }
            };
            walk(walk, doc.scene.nodes, 0.f);
            return buttons;
        };
        for (float offset : {0.f, 40.26f, 300.f, 1680.7f, 1910.f, 35.5f, -10.f}) {
            CHECK(fast.ProjectScroll(offset));
            auto actual = fast.Emit(*frozen, 120, 100, EmitLayout::Screen);
            scrolling.scrollOffset = offset;
            auto fresh = EvaluateTree(*view, data, scrolling, 120, 100);
            auto expected = reference.Emit(*fresh, 120, 100, EmitLayout::Screen);
            CHECK(visible(actual).size() >= 5 && visible(actual) == visible(expected));
            CHECK(std::abs(fast.Thumb().top - reference.Thumb().top) < 0.001f);
            CHECK(!SceneHasId(actual, offset > 1500 ? "fb:0" : "fb:99"));
        }
        fast.ClearScrollIndex();
        CHECK(!fast.ProjectScroll(5));
    }
    {
        auto label =
            Make("zero_scale", "label", R"({"size":[80,20],"text":"Invisible label","font_scale_factor":0})");
        auto layout = EvaluateTree(*label, data, svc, 320, 180);
        CHECK(layout);
        CHECK(!SceneHasText(emitter.Emit(*layout, 320, 180, EmitLayout::Screen), "Invisible label"));
    }
    {
        auto edit = Make("edit", "edit_box", R"({"size":[80,20],"place_holder_control":"example"})");
        edit->children.push_back(Make("display_text", "label", R"({"size":[80,20],"text":""})"));
        auto wrapper = Make("visibility_panel", "panel", R"({"size":[80,20]})");
        wrapper->children.push_back(Make("example", "label", R"({"size":[80,20],"text":"000000"})"));
        edit->children.push_back(std::move(wrapper));
        auto layout = EvaluateTree(*edit, data, svc, 320, 180);
        CHECK(layout);
        std::string entered;
        bool focused = false;
        emitter.SetEditText([&](const LNode&, std::string& text, std::string& placeholder, bool& isFocused) {
            text = entered;
            placeholder = "Fallback example";
            isFocused = focused;
            return true;
        });
        const auto emit = [&] {
            return emitter.Emit(*layout, 320, 180, EmitLayout::Screen);
        };
        auto idle = emit();
        CHECK(SceneHasText(idle, "000000") && !SceneHasText(idle, "Fallback example"));
        focused = true;
        CHECK(!SceneHasText(emit(), "000000"));
        entered = "47";
        auto editing = emit();
        CHECK(SceneHasText(editing, "47_") && !SceneHasText(editing, "000000"));
        focused = false;
        auto filled = emit();
        CHECK(SceneHasText(filled, "47") && !SceneHasText(filled, "000000"));
        entered.clear();
        CHECK(SceneHasText(emit(), "000000"));
        edit->children.pop_back();
        layout = EvaluateTree(*edit, data, svc, 320, 180);
        CHECK(layout && SceneHasText(emit(), "Fallback example"));
        emitter.SetEditText({});
    }
    auto root = Make("root", "panel", "{}");
    auto ancestor =
        Make("ancestor", "panel", R"({"size":[120,60],"propagate_alpha":true,"anims":["@test.delay"]})");
    auto intermediate = Make("middle", "panel", R"({"size":["100%","100%"]})");
    intermediate->children.push_back(Button());
    ancestor->children.push_back(std::move(intermediate));
    root->children.push_back(std::move(ancestor));
    FormContentGate buttonGate, textGate;
    for (double t : {0.0, 0.03, 0.15, 0.35, 0.8}) {
        anim.now = t;
        auto layout = EvaluateTree(*root, data, svc, 320, 180);
        CHECK(layout);
        auto scene = emitter.Emit(*layout, 320, 180, EmitLayout::Screen);
        const auto buttons = CheckFormButtons(*layout, scene, anim);
        const auto text = CheckFormText(*layout, scene, anim, "Default");
        CHECK(buttonGate.Accept(buttons) && textGate.Accept(text));
        if (t < 0.05) {
            CHECK(buttons == FormContentState::Pending && text == FormContentState::Pending);
            CHECK(!SceneHasId(scene, "fb:", true) && !SceneHasText(scene, "Default"));
            CHECK(!buttonGate.validated && !textGate.validated && anim.animating);
        } else {
            CHECK(buttons == FormContentState::Present && text == FormContentState::Present);
            CHECK(buttonGate.validated && textGate.validated);
        }
    }
    // A subsequent authored visibility change must not replace a validated form.
    CHECK(buttonGate.Accept(FormContentState::Missing) && textGate.Accept(FormContentState::Missing));
    buttonGate = {};
    textGate = {};
    CHECK(!buttonGate.Accept(FormContentState::Missing) && !textGate.Accept(FormContentState::Missing));

    // Unrelated animated art must not conceal a genuinely broken form forever.
    {
        // A news banner beside the buttons: arrows with pack events turn both cyclers, number keys
        // press their button from anywhere, and a button without an action still reacts to the pointer.
        auto library = UiLibrary::WithDocument(nullptr, Parse(R"json({
            "namespace":"test",
            "news":{"type":"panel","size":[200,100],"controls":[
                {"banner":{"type":"image_cycler","size":[100,40],"next_sub_page_button_name":"button.news_next",
                    "prev_sub_page_button_name":"button.news_prev",
                    "images":[{"texture_path":"textures/one"},{"texture_path":"textures/two"}]}},
                {"caption":{"type":"label_cycler","size":[100,10],"next_sub_page_button_name":"button.news_next",
                    "prev_sub_page_button_name":"button.news_prev","text_labels":["First","Second"]}},
                {"next":{"type":"button","size":[10,40],"button_mappings":[
                    {"from_button_id":"button.menu_select","to_button_id":"button.news_next","mapping_type":"pressed"}]}},
                {"row":{"type":"button","size":[80,20],"collection_name":"form_buttons","collection_index":0,
                    "default_control":"rest","hover_control":"hot","pressed_control":"held","button_mappings":[
                    {"from_button_id":"button.menu_select","to_button_id":"button.form_button_click","mapping_type":"pressed"},
                    {"from_button_id":"button.slot1","to_button_id":"button.form_button_click","mapping_type":"global"}],
                    "controls":[{"rest":{"type":"image","texture":"textures/rest"}},
                        {"hot":{"type":"image","texture":"textures/hot"}},
                        {"held":{"type":"image","texture":"textures/held"}}]}},
                {"stage":{"type":"button","size":[50,50],"default_control":"rest","hover_control":"hot",
                    "button_mappings":[],"controls":[{"rest":{"type":"image","texture":"textures/still"}},
                        {"hot":{"type":"image","texture":"textures/lively"}}]}}
            ]}
        })json"));
        BuildReport report;
        auto news = BuildTree(*library, "test.news", EngineRootVariables(), report);
        CHECK(news && report.invalidControls.empty());
        CyclerPages pages;
        auto services = svc;
        services.cyclerPages = &pages;
        EvaluationCache cache;
        const LNode* layout = nullptr;
        const auto build = [&] {
            layout = EvaluateTree(*news, data, services, cache, 200, 100);
            return emitter.Emit(*layout, 200, 100, EmitLayout::Screen);
        };
        const auto shows = [](const SceneDoc& doc, std::string_view texture) -> const SceneNode* {
            const auto find = [&](auto& self, const std::vector<SceneNode>& nodes,
                                  const SceneNode* owner) -> const SceneNode* {
                for (const auto& n : nodes) {
                    if (n.src == texture)
                        return owner ? owner : &n;
                    if (const auto* found = self(self, n.children, &n))
                        return found;
                }
                return nullptr;
            };
            return find(find, doc.scene.nodes, nullptr);
        };
        auto doc = build();
        CHECK(shows(doc, "textures/one") && !shows(doc, "textures/two") && SceneHasText(doc, "First"));
        CHECK(SceneHasId(doc, "jb:button.news_next") && SceneHasId(doc, "fb:0"));
        CHECK(shows(doc, "textures/rest")->cls == "df" && shows(doc, "textures/hot")->cls == "hv up" &&
              shows(doc, "textures/held")->cls == "pr");
        CHECK(shows(doc, "textures/still")->cls == "df" && shows(doc, "textures/lively")->cls == "hv");
        CHECK(!TurnCyclerPages(*layout, "button.other", pages) && !TurnCyclerPages(*layout, "", pages));
        CHECK(TurnCyclerPages(*layout, PackButtonEvent("jb:button.news_next"), pages));
        doc = build();
        CHECK(shows(doc, "textures/two") && !shows(doc, "textures/one") && SceneHasText(doc, "Second"));
        CHECK(TurnCyclerPages(*layout, "button.news_next", pages)); // wraps to the first page
        CHECK(shows(build(), "textures/one"));
        CHECK(TurnCyclerPages(*layout, "button.news_prev", pages)); // and back to the last one
        CHECK(shows(build(), "textures/two"));
        CHECK(ShortcutCommand(*layout, "button.slot1") == "fb:0");
        CHECK(ShortcutCommand(*layout, "button.slot2").empty());
    }
    anim = {};
    auto broken = Make("broken", "panel", "{}");
    auto transparent = Make("transparent", "panel", R"({"size":[120,60],"alpha":0,"propagate_alpha":true})");
    transparent->children.push_back(Button());
    broken->children.push_back(std::move(transparent));
    broken->children.push_back(Make("art", "image", R"({"size":[10,10],"anims":["@test.decor"]})"));
    auto layout = EvaluateTree(*broken, data, svc, 320, 180);
    auto scene = emitter.Emit(*layout, 320, 180, EmitLayout::Screen);
    CHECK(anim.animating && CheckFormButtons(*layout, scene, anim) == FormContentState::Missing);
    CHECK(CheckFormText(*layout, scene, anim, "Default") == FormContentState::Missing);

    // A known screen entrance can create its controls later. The exception
    // expires at the authored duration even when no action was ever created.
    anim = {};
    auto wait = Make("wait", "panel", R"({"anims":["@test.enter"]})");
    layout = EvaluateTree(*wait, data, svc, 320, 180);
    scene = emitter.Emit(*layout, 320, 180, EmitLayout::Screen);
    CHECK(CheckFormButtons(*layout, scene, anim) == FormContentState::Pending);
    anim.now = 0.21;
    layout = EvaluateTree(*wait, data, svc, 320, 180);
    scene = emitter.Emit(*layout, 320, 180, EmitLayout::Screen);
    CHECK(CheckFormButtons(*layout, scene, anim) == FormContentState::Missing);

    // An explicit wait and a finite fade leading into a decorative loop are
    // both valid entrances, unlike an unrelated looping animation.
    for (const char* props : {R"({"alpha":0,"propagate_alpha":true,"anims":["@test.wait"]})",
                              R"({"alpha":0,"propagate_alpha":true,"anims":["@test.fade_then_loop"]})"}) {
        anim = {};
        auto start = Make("start", "panel", props);
        start->children.push_back(Button());
        layout = EvaluateTree(*start, data, svc, 320, 180);
        scene = emitter.Emit(*layout, 320, 180, EmitLayout::Screen);
        CHECK(CheckFormButtons(*layout, scene, anim) == FormContentState::Pending);
        anim.now = 0.20;
        layout = EvaluateTree(*start, data, svc, 320, 180);
        scene = emitter.Emit(*layout, 320, 180, EmitLayout::Screen);
        CHECK(CheckFormButtons(*layout, scene, anim) == FormContentState::Present);
    }
    std::cout << "form entrance, retained validation, missing forms and decorative-loop regressions passed\n";
}
