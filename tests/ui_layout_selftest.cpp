#include "client/ui/UiLayout.hpp"
#include "client/ui/UiExpr.hpp"
#include "client/ui/TenFont.hpp"
#include <gtest/gtest.h>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <chrono>
using namespace perlin;
using namespace perlin::ui;
// Layout-only test: simulate availability and font metrics without loading game assets.
namespace perlin::ui {
    bool IsTenFontType(const std::string&) {
        return false;
    }
    TenFont& TenFont::Instance(FontKind) {
        static TenFont font;
        return font;
    }
    void TenFont::EnsureLoaded() {}
    static bool mockFontsAvailable = false;
    FontKind TenFont::Resolve(FontKind kind) {
        return mockFontsAvailable ? kind : FontKind::Bitmap;
    }
    uint32_t TenFont::Revision() {
        return 0;
    }
}
namespace {
    class Data : public UiData {
    public:
        double live = 10;
        bool shown = true;
        std::string title;
        bool Global(const std::string& name, json::Value& out) const override {
            if (name == "#live") {
                out = json::Value(live);
                return true;
            }
            if (name == "#shown") {
                out = json::Value(shown);
                return true;
            }
            return false;
        }
        int CollectionSize(const std::string& name) const override {
            return name == "rows" ? 3 : 0;
        }
        bool CollectionValue(const std::string& name, int row, const std::string& binding,
                             json::Value& out) const override {
            if (name != "rows" || row < 0 || row >= 3 || binding != "#image")
                return false;
            out = json::Value("texture_" + std::to_string(row));
            return true;
        }
        std::vector<FactoryItem> Factory(const std::string& name) const override {
            if (name == "titles")
                return {{"title", {{"$title_text", json::Value(title)}}}};
            if (name != "rows")
                return {};
            return {{"button", {}, "rows", 0}, {"button", {}, "rows", 1}, {"button", {}, "rows", 2}};
        }
    };
    std::unique_ptr<Node> Make(const char* id, const char* type, const char* props) {
        auto n = std::make_unique<Node>();
        n->name = id;
        n->path = id;
        n->type = type;
        std::string error;
        EXPECT_TRUE(json::Value::Parse(props, n->props, error));
        return n;
    }
}

class UiLayoutTest : public testing::Test {
protected:
    Data data;
    UiServices svc;
};

TEST_F(UiLayoutTest, FontsFallBack) {
    UiServices fontServices;
    fontServices.textWidth = [](const std::string& text, float scale, FontKind font) {
        return static_cast<float>(text.size()) * (5 + static_cast<int>(font)) * scale;
    };
    fontServices.lineHeight = [](float scale, FontKind font) {
        return (9 + static_cast<int>(font)) * scale;
    };
    auto root = Make("font_test", "screen", R"({"size":[200,100]})");
    root->children.push_back(Make("ten", "label", R"({"text":"same","font_type":"MinecraftTen"})"));
    root->children.push_back(Make("seven", "label", R"({"text":"same","font_type":"minecraft_seven"})"));
    root->children.push_back(Make("five", "label", R"({"text":"same","font_type":"MinecraftFive-Regular"})"));
    mockFontsAvailable = true;
    auto withFonts = EvaluateTree(*root, data, fontServices, 200, 100);
    ASSERT_EQ(withFonts->kids.size(), 3);
    for (int i = 0; i < 3; ++i) {
        EXPECT_NEAR(withFonts->kids[i]->textWidth, 24 + 4 * i, 0.001f);
        EXPECT_NEAR(withFonts->kids[i]->h, 10 + i, 0.001f);
    }
    mockFontsAvailable = false;
    auto withoutFonts = EvaluateTree(*root, data, fontServices, 200, 100);
    for (const auto& kid : withoutFonts->kids) {
        EXPECT_NEAR(kid->textWidth, 20, 0.001f);
        EXPECT_NEAR(kid->h, 8, 0.001f); // bitmap fallback: the game's 8-unit first-line box
    }
}

TEST_F(UiLayoutTest, StacksFitTheirContent) {
    auto cards = Make("cards", "stack_panel", R"({"size":["100%c","100%c"],"orientation":"horizontal"})");
    cards->children.push_back(Make("one", "panel", R"({"size":[31,14]})"));
    cards->children.push_back(Make("two", "panel", R"({"size":[25,12]})"));
    cards->children.push_back(Make("three", "panel", R"({"size":[18,16]})"));
    auto outer = Make("outer", "screen", R"({"size":[200,100]})");
    outer->children.push_back(std::move(cards));
    const auto layout = EvaluateTree(*outer, data, svc, 200, 100);
    ASSERT_EQ(layout->kids.size(), 1);
    EXPECT_NEAR(layout->kids[0]->w, 74, 0.001f);
    EXPECT_NEAR(layout->kids[0]->h, 16, 0.001f);
}

TEST_F(UiLayoutTest, SizesFollowTheirUnits) {
    auto root = Make("root", "screen", R"({"size":[50,50]})");
    root->children.push_back(Make(
        "cross", "panel",
        R"({"size":["200%y + 5px",40],"anchor_from":"top_left","anchor_to":"top_left","offset":["50%x","-25%y"]})"));
    root->children.push_back(
        Make("other", "panel",
             R"({"size":["25%","50%x"],"anchor_from":"bottom_right","anchor_to":"bottom_right"})"));
    root->children.push_back(Make("default", "panel", R"({"size":["default","default"]})"));
    auto stack =
        Make("stack", "stack_panel", R"({"size":[100,100],"anchor_from":"top_left","anchor_to":"top_left"})");
    stack->children.push_back(Make("fixed", "panel", R"({"size":[20,20],"offset":[3,4]})"));
    stack->children.push_back(Make("fill1", "panel", R"({"size":[20,"fill"]})"));
    stack->children.push_back(Make("fill2", "panel", R"({"size":[20,"fill"]})"));
    root->children.push_back(std::move(stack));
    auto grid = Make(
        "grid", "grid",
        R"({"size":["100%c","100%c"],"grid_dimensions":[3,2],"anchor_from":"top_left","anchor_to":"top_left"})");
    grid->children.push_back(Make("cell", "panel", R"({"size":[10,20],"grid_position":[2,1]})"));
    root->children.push_back(std::move(grid));
    auto vertical = Make(
        "vertical", "grid",
        R"({"size":["100%c","100%c"],"grid_dimensions":[2,2],"grid_fill_direction":"vertical","anchor_from":"top_left","anchor_to":"top_left"})");
    for (int i = 0; i < 4; ++i)
        vertical->children.push_back(Make("cell", "panel", R"({"size":[10,20]})"));
    root->children.push_back(std::move(vertical));
    auto n = EvaluateTree(*root, data, svc, 320, 180);
    ASSERT_TRUE(n);
    ASSERT_EQ(n->kids.size(), 6);
    const auto& cross = *n->kids[0];
    EXPECT_NEAR(cross.w, 85, 0.001f);
    EXPECT_NEAR(cross.h, 40, 0.001f);
    EXPECT_NEAR(cross.x, 42.5f, 0.001f);
    EXPECT_NEAR(cross.y, -10, 0.001f);
    const auto& other = *n->kids[1];
    EXPECT_NEAR(other.w, 80, 0.001f);
    EXPECT_NEAR(other.h, 40, 0.001f);
    EXPECT_NEAR(other.x, 240, 0.001f);
    EXPECT_NEAR(other.y, 140, 0.001f);
    EXPECT_NEAR(n->kids[2]->w, 320, 0.001f);
    EXPECT_NEAR(n->kids[2]->h, 180, 0.001f);
    const auto& s = *n->kids[3];
    EXPECT_NEAR(s.kids[0]->x, 3, 0.001f);
    EXPECT_NEAR(s.kids[0]->y, 4, 0.001f);
    EXPECT_NEAR(s.kids[1]->h, 40, 0.001f);
    EXPECT_NEAR(s.kids[1]->y, 20, 0.001f);
    EXPECT_NEAR(s.kids[2]->h, 40, 0.001f);
    EXPECT_NEAR(s.kids[2]->y, 60, 0.001f);
    const auto& g = *n->kids[4];
    EXPECT_NEAR(g.w, 30, 0.001f);
    EXPECT_NEAR(g.h, 40, 0.001f);
    EXPECT_NEAR(g.kids[0]->x, 20, 0.001f);
    EXPECT_NEAR(g.kids[0]->y, 20, 0.001f);
    const auto& v = *n->kids[5];
    EXPECT_NEAR(v.kids[1]->x, 0, 0.001f);
    EXPECT_NEAR(v.kids[1]->y, 20, 0.001f);
    EXPECT_NEAR(v.kids[2]->x, 10, 0.001f);
    EXPECT_NEAR(v.kids[2]->y, 0, 0.001f);
}

TEST_F(UiLayoutTest, SizeLimits) {
    auto constraint = Make("constraint", "panel", R"({"size":[80,50],"max_size":[0,20]})");
    auto constraints = Make("constraints", "screen", "{}");
    constraints->children.push_back(std::move(constraint));
    auto sized = EvaluateTree(*constraints, data, svc, 320, 180);
    EXPECT_NEAR(sized->kids[0]->w, 80, 0.001f);
    EXPECT_NEAR(sized->kids[0]->h, 20, 0.001f);
    auto dependent = Make("dependent", "screen", "{}");
    dependent->children.push_back(Make("square", "panel", R"({"size":["100%","100%x"],"max_size":[100,0]})"));
    dependent->children.push_back(Make("inverse", "panel", R"({"size":["200%y",80],"max_size":[0,30]})"));
    auto dependentTree = EvaluateTree(*dependent, data, svc, 320, 180);
    EXPECT_NEAR(dependentTree->kids[0]->w, 100, 0.001f);
    EXPECT_NEAR(dependentTree->kids[0]->h, 100, 0.001f);
    EXPECT_NEAR(dependentTree->kids[1]->w, 60, 0.001f);
    EXPECT_NEAR(dependentTree->kids[1]->h, 30, 0.001f);
}

TEST_F(UiLayoutTest, RemainingSpaceAndPriority) {
    auto remaining = Make("remaining", "screen", "{}");
    auto siblings = Make("siblings", "stack_panel", R"({"size":[100,100],"orientation":"vertical"})");
    siblings->children.push_back(Make("fixed", "panel", R"({"size":[20,20]})"));
    siblings->children.push_back(Make("same", "panel", R"({"size":[20,"100%sm"]})"));
    siblings->children.push_back(Make("fill", "panel", R"({"size":[20,"fill"]})"));
    remaining->children.push_back(std::move(siblings));
    auto priority = Make("priority", "stack_panel", R"({"size":[100,40],"use_priority":true})");
    priority->children.push_back(Make("first", "panel", R"({"size":[20,30],"priority":1})"));
    priority->children.push_back(Make("second", "panel", R"({"size":[20,30],"priority":2})"));
    remaining->children.push_back(std::move(priority));
    auto rem = EvaluateTree(*remaining, data, svc, 320, 180);
    EXPECT_NEAR(rem->kids[0]->kids[1]->h, 20, 0.001f);
    EXPECT_NEAR(rem->kids[0]->kids[2]->h, 60, 0.001f);
    EXPECT_TRUE(rem->kids[1]->kids[0]->visible);
    EXPECT_FALSE(rem->kids[1]->kids[1]->visible);
}

TEST_F(UiLayoutTest, IgnoredBindingsAreSkipped) {
    auto ignored = Make("ignored", "panel", "{}");
    json::Value ignoredBinding;
    std::string ignoredError;
    EXPECT_TRUE(json::Value::Parse(
        R"UI({"ignored":"(not #shown)","binding_name":"#live","binding_name_override":"#number"})UI",
        ignoredBinding, ignoredError));
    ignored->bindings.push_back(ignoredBinding);
    auto ignoredTree = EvaluateTree(*ignored, data, svc, 320, 180);
    EXPECT_TRUE(ignoredTree->bag.Find("#number"));
    EXPECT_EQ(ignoredTree->bag.Find("#number")->NumberOr(0), 10);
    data.shown = false;
    ignoredTree = EvaluateTree(*ignored, data, svc, 320, 180);
    EXPECT_FALSE(ignoredTree->bag.Find("#number"));
    data.shown = true;
}

TEST_F(UiLayoutTest, TitlesRouteTheScreen) {
    // Title payload is not available when a deferred template is compiled.
    // A single cached template must instantiate only the active native title route,
    // including conditional properties and nested ignored controls.
    namespace fs = std::filesystem;
    const auto dir =
        fs::temp_directory_path() /
        ("perlin-ui-title-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(dir);
    std::ofstream(dir / "routes.json") << R"UI({"namespace":"routes",
            "inventory":{"type":"screen","$content|default":"routes.vanilla",
                "variables":[{"requires":"(('%.6s' * $container_title) = 'shop:*')",
                              "$content":"routes.shop"}],
                "controls":[{"contents@$content":{}}]},
            "vanilla":{"type":"label","text":"Vanilla inventory"},
            "shop":{"type":"grid","collection_name":"rows","grid_dimensions":[9,3],"size":[0,0],
                "controls":[{"item":{"type":"label","grid_position":[1,6],"size":[40,20],"text":"#image",
                    "bindings":[{"binding_type":"collection","binding_collection_name":"rows",
                                 "binding_name":"#image"}]}}]},
            "root":{"type":"panel","factory":{"name":"titles","control_ids":{"title":"routes.content"}}},
            "content":{"type":"panel","controls":[
                {"queue":{"type":"label","ignored":"(($title_text - 'show_top') = $title_text)",
                    "variables":[{"requires":"(not (($title_text - 'show_top') = $title_text))","$caption":"queue"}],"text":"$caption"}},
                {"boxing":{"type":"label","ignored":"(($title_text - '&boxing') = $title_text)","text":"boxing"}},
                {"normal":{"type":"label","ignored":"(not (($title_text - 'show_top') = $title_text) or not (($title_text - '&boxing') = $title_text))","text":"$title_text"}}
            ]}})UI";
    UiLibrary lib;
    lib.SetRoots({dir.string()});
    EXPECT_TRUE(lib.Scan());
    BuildReport report;
    const Vars screenVars{{"$container_title", json::Value(std::string("#container_title"))}};
    Vars screenBindings{{"#container_title", json::Value(std::string("shop:*Player's tools"))}};
    auto inventory = BuildTree(lib, "routes.inventory", screenVars, report, true, &screenBindings);
    ASSERT_TRUE(inventory);
    ASSERT_EQ(inventory->children.size(), 1);
    EXPECT_EQ(inventory->children[0]->type, "grid");
    auto inventoryLayout = EvaluateTree(*inventory, data, svc, 320, 180);
    ASSERT_EQ(inventoryLayout->kids[0]->kids.size(), 1);
    const auto& item = *inventoryLayout->kids[0]->kids[0];
    EXPECT_EQ(item.collection, "rows");
    EXPECT_EQ(item.index, 55);
    EXPECT_TRUE(item.visible);
    EXPECT_NEAR(item.y, 0, 0.001f);
    EXPECT_NEAR(item.x, 0, 0.001f);
    screenBindings["#container_title"] = json::Value(std::string("Player's chest"));
    inventory = BuildTree(lib, "routes.inventory", screenVars, report, true, &screenBindings);
    ASSERT_TRUE(inventory);
    ASSERT_EQ(inventory->children.size(), 1);
    EXPECT_EQ(inventory->children[0]->type, "label");
    auto radio = Make("radio", "panel", "{}");
    radio->children.push_back(
        Make("first", "toggle", R"({"radio_toggle_group":true,"toggle_name":"category"})"));
    radio->children.push_back(
        Make("second", "toggle", R"({"radio_toggle_group":true,"toggle_name":"category"})"));
    const std::unordered_map<std::string, int> selection{{"category", 1}};
    UiServices radioServices;
    radioServices.radioSelection = &selection;
    auto selected = EvaluateTree(*radio, data, radioServices, 320, 180);
    EXPECT_FALSE(Truthy(*selected->kids[0]->bag.Find("#toggle_state")));
    EXPECT_TRUE(Truthy(*selected->kids[1]->bag.Find("#toggle_state")));
    auto screen = BuildTree(lib, "routes.root", {}, report, true);
    ASSERT_TRUE(screen);
    UiServices runtime = svc;
    runtime.factoryTemplate = [&](DeferredFactory& f) {
        return CompileFactory(lib, f, report);
    };
    for (const auto& [payload, expected] : std::vector<std::pair<std::string, std::string>>{
             {"Searching for SkyWars show_top", "queue"},
             {"&boxingw~d", "boxing"},
             {"Normal title with an apostrophe's text", "normal"},
             {"Game found!show_top", "queue"}}) {
        data.title = payload;
        auto frame = EvaluateTree(*screen, data, runtime, 320, 180);
        ASSERT_TRUE(frame);
        ASSERT_EQ(frame->kids.size(), 1);
        ASSERT_EQ(frame->kids[0]->kids.size(), 1);
        const auto& route = *frame->kids[0]->kids[0];
        EXPECT_EQ(route.id, expected);
        EXPECT_EQ(route.text, (expected == "normal" ? payload : expected));
    }
    fs::remove_all(dir);
}

TEST_F(UiLayoutTest, FactoriesBuildOnlyWhatShows) {
    // A single lazy factory wrapper contains explicitly indexed children. All
    // three must read different rows, with source-control names scoped to each card.
    auto lazy = Make("lazy", "panel", R"({"factory":{"name":"rows","max_children_size":1}})");
    auto wrapper = Make("wrapper", "panel", "{}");
    for (int i = 0; i < 3; ++i) {
        const auto props =
            std::string("{\"collection_name\":\"rows\",\"collection_index\":") + std::to_string(i) + "}";
        auto card = Make("card", "panel", props.c_str());
        auto source = Make("source", "panel", "{}");
        json::Value bind;
        std::string error;
        EXPECT_TRUE(json::Value::Parse(
            R"({"binding_type":"collection","binding_collection_name":"rows","binding_name":"#image"})", bind,
            error));
        source->bindings.push_back(bind);
        card->children.push_back(std::move(source));
        auto image = Make("icon", "image", R"({"size":[10,10]})");
        EXPECT_TRUE(json::Value::Parse(
            R"({"binding_type":"view","source_control_name":"source","resolve_sibling_scope":true,"source_property_name":"#image","target_property_name":"#texture"})",
            bind, error));
        image->bindings.push_back(bind);
        card->children.push_back(std::move(image));
        wrapper->children.push_back(std::move(card));
    }
    lazy->factoryControls.emplace_back("button", std::move(wrapper));
    auto evaluated = EvaluateTree(*lazy, data, svc, 320, 180);
    ASSERT_TRUE(evaluated);
    ASSERT_EQ(evaluated->kids.size(), 1);
    ASSERT_EQ(evaluated->kids[0]->kids.size(), 3);
    for (int i = 0; i < 3; ++i) {
        const auto& icon = *evaluated->kids[0]->kids[i]->kids[1];
        EXPECT_EQ(icon.index, i);
        EXPECT_EQ(icon.Str("texture"), "texture_" + std::to_string(i));
    }
}

TEST_F(UiLayoutTest, ScrollbarsFollowTheirContent) {
    // Native scroll_view field names and thumb extent follow the visible/content ratio.
    auto scrollRoot = Make(
        "scroll", "scroll_view",
        R"({"scroll_view_port":"vp","scroll_content":"rows","scrollbar_track":"rail","scrollbar_box":"thumb"})");
    auto vp = Make("vp", "panel", R"({"size":[80,100],"anchor_from":"top_left","anchor_to":"top_left"})");
    vp->children.push_back(
        Make("rows", "panel", R"({"size":[80,250],"anchor_from":"top_left","anchor_to":"top_left"})"));
    scrollRoot->children.push_back(std::move(vp));
    scrollRoot->children.push_back(
        Make("rail", "scroll_track",
             R"({"size":[10,100],"anchor_from":"top_left","anchor_to":"top_left","offset":[90,0]})"));
    auto thumbNode =
        Make("thumb", "scrollbar_box",
             R"({"size":[10,100],"anchor_from":"top_left","anchor_to":"top_left","offset":[90,0]})");
    thumbNode->children.push_back(Make("art", "image", R"({"size":["100%","100% - 2px"]})"));
    scrollRoot->children.push_back(std::move(thumbNode));
    svc.scrollOffset = 75;
    auto scrolled = EvaluateTree(*scrollRoot, data, svc, 100, 100);
    EXPECT_NEAR(scrolled->kids[2]->h, 40, 0.001f);
    EXPECT_NEAR(scrolled->kids[2]->ay, 30, 0.001f);
    EXPECT_NEAR(scrolled->kids[2]->scrollMax, 150, 0.001f);
    EXPECT_NEAR(scrolled->kids[2]->kids[0]->h, 38, 0.001f);
    svc.scrollOffset = 999;
    scrolled = EvaluateTree(*scrollRoot, data, svc, 100, 100);
    EXPECT_NEAR(scrolled->kids[2]->ay, 60, 0.001f);
    svc.scrollOffset = 0;
}

TEST_F(UiLayoutTest, TextureAnimations) {
    auto root = Make("root", "screen", R"({"size":[50,50]})");
    auto n = EvaluateTree(*root, data, svc, 320, 180);
    // Real Aseprite metadata uses nonuniform durations and nonzero atlas offsets.
    json::Value sheet;
    std::string error;
    EXPECT_TRUE(json::Value::Parse(
        R"({"meta":{"image":"atlas.png","size":{"w":48,"h":48}},"frames":[{"frame":{"x":0,"y":32,"w":16,"h":16},"duration":300},{"frame":{"x":16,"y":32,"w":16,"h":16},"duration":70},{"frame":{"x":32,"y":32,"w":16,"h":16},"duration":130}]})",
        sheet, error));
    auto meta = ParseTextureSidecar(sheet);
    ASSERT_TRUE(meta.animation);
    EXPECT_EQ(meta.animation->frames.size(), 3);
    EXPECT_EQ(meta.animation->Sample(0.0)->y, 32);
    EXPECT_EQ(meta.animation->Sample(0.31)->x, 16);
    EXPECT_EQ(meta.animation->Sample(0.38)->x, 32);
    EXPECT_EQ(meta.animation->Sample(0.51)->x, 0);
    EXPECT_EQ(meta.animation->Sample(1.0, false)->x, 32);
    auto animImage = Make("image", "image", R"({"texture":"atlas","uv":"@frames","uv_size":[16,16]})");
    AnimHost host;
    svc.anim = &host;
    svc.textureAnimation = [&](const std::string&) {
        return meta.animation;
    };
    svc.animDef = [](const std::string&, const std::string&) {
        json::Value v;
        std::string e;
        json::Value::Parse(R"({"anim_type":"aseprite_flip_book"})", v, e);
        return v;
    };
    auto frame0 = EvaluateTree(*animImage, data, svc, 320, 180);
    EXPECT_TRUE(frame0->Get("uv"));
    EXPECT_TRUE(frame0->Get("uv")->IsArray());
    EXPECT_EQ(frame0->Get("uv")->ArrayOrEmpty()[1].NumberOr(0), 32);
    host.now = .31;
    auto frame1 = EvaluateTree(*animImage, data, svc, 320, 180);
    EXPECT_EQ(frame1->Get("uv")->ArrayOrEmpty()[0].NumberOr(0), 16);
    EXPECT_TRUE(host.animating);
    host = AnimHost{};
    svc.animDef = [](const std::string&, const std::string&) {
        json::Value v;
        std::string e;
        json::Value::Parse(R"({"anim_type":"flip_book","frame_count":4,"fps":10,"looping":false})", v, e);
        return v;
    };
    svc.textureSize = [](const std::string&, int& w, int& h) {
        w = 64;
        h = 16;
        return true;
    };
    frame0 = EvaluateTree(*animImage, data, svc, 320, 180);
    host.now = .11;
    frame1 = EvaluateTree(*animImage, data, svc, 320, 180);
    EXPECT_NEAR(static_cast<float>(frame1->Get("uv")->ArrayOrEmpty()[0].NumberOr(0)), 16.f + 1.f / 256,
                0.001f);
    host.now = .22;
    frame1 = EvaluateTree(*animImage, data, svc, 320, 180);
    EXPECT_NEAR(static_cast<float>(frame1->Get("uv")->ArrayOrEmpty()[0].NumberOr(0)), 32.f + 1.f / 256,
                0.001f);
    EXPECT_TRUE(host.animating);
    host.now = .33;
    frame1 = EvaluateTree(*animImage, data, svc, 320, 180);
    host.now = 1;
    frame1 = EvaluateTree(*animImage, data, svc, 320, 180);
    EXPECT_NEAR(static_cast<float>(frame1->Get("uv")->ArrayOrEmpty()[0].NumberOr(0)), 48.f + 1.f / 256,
                0.001f);
    svc.textureSize = {};
}

TEST_F(UiLayoutTest, BindingsCanReadLaterControls) {
    std::string error;
    // Forward references must resolve without changing draw order.
    auto forward = Make("forward", "screen", "{}");
    auto consumer = Make("consumer", "panel", "{}");
    json::Value binding;
    EXPECT_TRUE(json::Value::Parse(
        R"({"binding_type":"view","source_control_name":"producer","resolve_sibling_scope":true,"source_property_name":"#foo","target_property_name":"#value"})",
        binding, error));
    consumer->bindings.push_back(binding);
    forward->children.push_back(std::move(consumer));
    forward->children.push_back(Make("producer", "panel", R"({"property_bag":{"#foo":42}})"));
    auto result = EvaluateTree(*forward, data, svc, 320, 180);
    EXPECT_EQ(result->kids[0]->id, "consumer");
    EXPECT_TRUE(result->kids[0]->bag.Find("#value"));
    EXPECT_EQ(result->kids[0]->bag.Find("#value")->NumberOr(0), 42);
}

TEST_F(UiLayoutTest, HiddenControlsWaitForTheirRoute) {
    std::string error;
    // A missing source must not expose raw server title-routing labels.
    auto hiddenRoute = Make("route_root", "screen", "{}");
    auto raw = Make("raw_title", "label", R"({"text":"Dku2V9T1KHXdR"})");
    json::Value routeVisible;
    EXPECT_TRUE(json::Value::Parse(
        R"({"binding_type":"view","source_control_name":"route_gate","resolve_sibling_scope":true,"source_property_name":"#allow","target_property_name":"#visible"})",
        routeVisible, error));
    raw->bindings.push_back(routeVisible);
    hiddenRoute->children.push_back(std::move(raw));
    auto hiddenFrame = EvaluateTree(*hiddenRoute, data, svc, 320, 180);
    ASSERT_EQ(hiddenFrame->kids.size(), 1);
    EXPECT_FALSE(hiddenFrame->kids[0]->visible);
    hiddenRoute->children.push_back(Make("route_gate", "panel", R"({"property_bag":{"#allow":true}})"));
    hiddenFrame = EvaluateTree(*hiddenRoute, data, svc, 320, 180);
    EXPECT_TRUE(hiddenFrame->kids[0]->visible);
}

TEST_F(UiLayoutTest, BindingsUseTheirScope) {
    std::string error;
    json::Value binding;
    EXPECT_TRUE(json::Value::Parse(
        R"({"binding_type":"view","source_control_name":"producer","resolve_sibling_scope":true,"source_property_name":"#foo","target_property_name":"#value"})",
        binding, error));
    // Sibling scope may reach a nested source in a neighboring container.
    auto scoped = Make("scoped", "screen", "{}");
    auto counts = Make("counts", "panel", "{}");
    counts->children.push_back(Make("producer", "panel", R"({"property_bag":{"#foo":43}})"));
    scoped->children.push_back(std::move(counts));
    auto nestedConsumer = Make("consumer", "panel", "{}");
    nestedConsumer->bindings.push_back(binding);
    scoped->children.push_back(std::move(nestedConsumer));
    auto result = EvaluateTree(*scoped, data, svc, 320, 180);
    EXPECT_TRUE(result->kids[1]->bag.Find("#value"));
    EXPECT_EQ(result->kids[1]->bag.Find("#value")->NumberOr(0), 43);
}

TEST_F(UiLayoutTest, BindingConditions) {
    std::string error;
    AnimHost host;
    svc.anim = &host;
    json::Value binding;
    // Conditional bindings maintain state per control instance.
    auto conditions = Make("conditions", "screen", R"({"enabled":false})");
    auto cond = Make("cond", "panel", R"({"visible":"#visible"})");
    for (
        const char* spec :
        {R"({"binding_name":"#shown","binding_name_override":"#visible"})",
         R"({"binding_name":"#live","binding_name_override":"#once","binding_condition":"once"})",
         R"({"binding_name":"#live","binding_name_override":"#active","binding_condition":"always_when_visible"})",
         R"({"binding_name":"#live","binding_name_override":"#enter","binding_condition":"visible"})",
         R"({"binding_name":"#live","binding_name_override":"#change","binding_condition":"visibility_changed"})",
         R"({"binding_name":"#live","binding_name_override":"#continuous","binding_condition":"none"})"}) {
        EXPECT_TRUE(json::Value::Parse(spec, binding, error));
        cond->bindings.push_back(binding);
    }
    conditions->children.push_back(std::move(cond));
    auto result = EvaluateTree(*conditions, data, svc, 320, 180);
    auto read = [&](const char* key) {
        return result->kids[0]->bag.Find(key)->NumberOr(-1);
    };
    EXPECT_FALSE(result->kids[0]->enabled);
    EXPECT_EQ(read("#once"), 10);
    EXPECT_EQ(read("#active"), 10);
    EXPECT_EQ(read("#enter"), 10);
    EXPECT_EQ(read("#continuous"), 10);
    data.live = 20;
    result = EvaluateTree(*conditions, data, svc, 320, 180);
    EXPECT_EQ(read("#once"), 10);
    EXPECT_EQ(read("#active"), 20);
    EXPECT_EQ(read("#enter"), 20);
    EXPECT_EQ(read("#change"), 10);
    EXPECT_EQ(read("#continuous"), 20);
    data.shown = false;
    data.live = 30;
    result = EvaluateTree(*conditions, data, svc, 320, 180);
    EXPECT_FALSE(result->kids[0]->visible);
    EXPECT_EQ(read("#active"), 20);
    EXPECT_EQ(read("#enter"), 20);
    EXPECT_EQ(read("#change"), 30);
    EXPECT_EQ(read("#continuous"), 30);
    data.shown = true;
    data.live = 40;
    result = EvaluateTree(*conditions, data, svc, 320, 180);
    EXPECT_EQ(read("#enter"), 40);
    EXPECT_EQ(read("#once"), 10);
    EXPECT_EQ(read("#change"), 40);
    EXPECT_EQ(read("#continuous"), 40);
}

TEST_F(UiLayoutTest, AlphaAnimations) {
    AnimHost host;
    svc.anim = &host;
    // Entry event and explicit play/reset are independent of frame rate.
    auto gated = Make(
        "gated", "screen",
        R"({"anims":[{"anim_type":"alpha","from":0,"to":1,"duration":1,"play_event":"screen.entrance_push","end_event":"entered","reset_event":"again"}]})");
    auto result = EvaluateTree(*gated, data, svc, 320, 180);
    EXPECT_NEAR(result->alpha, 0, 0.001f);
    host.now = .5;
    result = EvaluateTree(*gated, data, svc, 320, 180);
    EXPECT_NEAR(result->alpha, .5, 0.001f);
    host.now = 1;
    result = EvaluateTree(*gated, data, svc, 320, 180);
    EXPECT_NEAR(result->alpha, 1, 0.001f);
    EXPECT_TRUE(host.events.contains("entered"));
    host.Fire("again");
    host.Fire("screen.entrance_push");
    result = EvaluateTree(*gated, data, svc, 320, 180);
    EXPECT_NEAR(result->alpha, 0, 0.001f);
}

TEST_F(UiLayoutTest, ExitTransitions) {
    AnimHost host;
    svc.anim = &host;
    // Exit must supersede the completed entrance even when declared first.
    auto transition = Make(
        "transition", "screen",
        R"({"anims":[{"anim_type":"alpha","from":1,"to":0,"duration":0.2,"play_event":"screen.exit_pop"},{"anim_type":"alpha","from":0,"to":1,"duration":0.2,"play_event":"screen.entrance_push"}]})");
    auto result = EvaluateTree(*transition, data, svc, 320, 180);
    EXPECT_NEAR(result->alpha, 0, 0.001f);
    host.now = .3;
    result = EvaluateTree(*transition, data, svc, 320, 180);
    EXPECT_NEAR(result->alpha, 1, 0.001f);
    host.Fire("screen.exit_pop");
    result = EvaluateTree(*transition, data, svc, 320, 180);
    EXPECT_TRUE(host.TransitionActive("screen.exit_pop"));
    host.now = .4;
    result = EvaluateTree(*transition, data, svc, 320, 180);
    EXPECT_NEAR(result->alpha, .5, 0.001f);
    host.now = .6;
    result = EvaluateTree(*transition, data, svc, 320, 180);
    EXPECT_NEAR(result->alpha, 0, 0.001f);
    EXPECT_FALSE(host.TransitionActive("screen.exit_pop"));
}

TEST_F(UiLayoutTest, AlphaMultipliesDownTheTree) {
    AnimHost host;
    svc.anim = &host;
    // A propagated window fade survives intermediate layout-only panels.
    auto fadeRoot = Make("fade", "screen", R"({"alpha":0.5,"propagate_alpha":true})");
    auto branch = Make("branch", "panel", R"({"alpha":0.4})");
    auto branchChild = Make("child", "panel", R"({"alpha":0.5,"propagate_alpha":true})");
    branchChild->children.push_back(Make("ink", "label", R"({"text":"test"})"));
    branch->children.push_back(std::move(branchChild));
    fadeRoot->children.push_back(std::move(branch));
    auto result = EvaluateTree(*fadeRoot, data, svc, 320, 180);
    EXPECT_NEAR(result->kids[0]->alpha, .2f, 0.001f);
    EXPECT_NEAR(result->kids[0]->kids[0]->alpha, .25f, 0.001f);
    EXPECT_NEAR(result->kids[0]->kids[0]->kids[0]->alpha, .25f, 0.001f);
}

TEST_F(UiLayoutTest, ExitWaitsForItsLongestAnimation) {
    AnimHost host;
    svc.anim = &host;
    // Match the authored hold (180ms) + tail (50ms), not a two-second timeout.
    auto hold = Make(
        "hold", "screen",
        R"({"anims":[{"anim_type":"alpha","from":1,"to":1,"duration":0.18,"play_event":"screen.exit_pop","next":{"anim_type":"alpha","from":1,"to":0,"duration":0.05,"end_event":"screen.exit_end"}}],"propagate_alpha":true})");
    auto content = Make(
        "content", "panel",
        R"({"anims":[{"anim_type":"alpha","from":1,"to":0,"duration":0.18,"play_event":"screen.exit_pop"}],"propagate_alpha":true})");
    auto nesting = Make("nested", "panel", "{}");
    nesting->children.push_back(Make("card", "image", R"({"texture":"card"})"));
    content->children.push_back(std::move(nesting));
    hold->children.push_back(std::move(content));
    auto result = EvaluateTree(*hold, data, svc, 320, 180);
    host.now = 1;
    host.Fire("screen.exit_pop");
    result = EvaluateTree(*hold, data, svc, 320, 180);
    EXPECT_NEAR(host.TransitionRemaining("screen.exit_pop"), .23, 0.001f);
    host.now = 1.09;
    result = EvaluateTree(*hold, data, svc, 320, 180);
    EXPECT_NEAR(result->kids[0]->kids[0]->kids[0]->alpha, .5, 0.001f);
    host.now = 1.181;
    result = EvaluateTree(*hold, data, svc, 320, 180);
    EXPECT_NEAR(result->kids[0]->kids[0]->kids[0]->alpha, 0, 0.001f);
    EXPECT_TRUE(host.TransitionActive("screen.exit_pop"));
    host.now = 1.231;
    result = EvaluateTree(*hold, data, svc, 320, 180);
    EXPECT_FALSE(host.TransitionActive("screen.exit_pop"));
    EXPECT_TRUE(host.events.contains("screen.exit_end"));
}

TEST_F(UiLayoutTest, HiddenAnimationsDoNotDelayTheExit) {
    AnimHost host;
    svc.anim = &host;
    // Unanimated and invisible forms cannot create a ghost layer.
    auto quiet = Make("quiet", "screen", "{}");
    quiet->children.push_back(Make(
        "invisible", "panel",
        R"({"visible":false,"anims":[{"anim_type":"alpha","from":1,"to":0,"duration":10,"play_event":"screen.exit_pop"}]})"));
    auto result = EvaluateTree(*quiet, data, svc, 320, 180);
    host.Fire("screen.exit_pop");
    result = EvaluateTree(*quiet, data, svc, 320, 180);
    EXPECT_FALSE(host.TransitionActive("screen.exit_pop"));
}

TEST_F(UiLayoutTest, ChatVisibilityRules) {
    std::string error;
    json::Value binding;
    std::vector<json::Value> chatRules;
    EXPECT_TRUE(json::Value::Parse(
        R"json({"binding_type":"view","source_property_name":"(('%.6s' * #text) = 'swhud.')","target_property_name":"#is_card"})json",
        binding, error));
    chatRules.push_back(binding);
    EXPECT_TRUE(json::Value::Parse(
        R"json({"binding_type":"view","source_property_name":"(not #is_card)","target_property_name":"#visible"})json",
        binding, error));
    chatRules.push_back(binding);
    auto rules = ChatVisibilityRules(chatRules);
    EXPECT_FALSE(ChatMessageVisible(rules, "swhud.f.example"));
    EXPECT_TRUE(ChatMessageVisible(rules, "ordinary chat"));
}
