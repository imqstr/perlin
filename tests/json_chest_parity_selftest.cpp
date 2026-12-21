#include "client/systems/text/McFont.hpp"
#include "client/ui/HudData.hpp"
#include "client/ui/SceneEmit.hpp"
#include "client/ui/draw/Style.hpp"
#include <iostream>

using namespace perlin;
using namespace perlin::ui;
namespace {
    struct ChestItems : UiData {
        bool Global(const std::string&, json::Value&) const override {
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
                {"without_tip@test.slot":{"collection_index":1,"offset":[30,0],"$hover_content":"test.border"}}
            ]},
            "slot":{"type":"input_panel","size":[20,20],"anchor_from":"top_left","anchor_to":"top_left","controls":[
                {"button":{"type":"button","size":[20,20],"hover_control":"hover","controls":[
                    {"hover@$hover_content":{}}
                ]}}
            ]},
            "tip":{"type":"panel","controls":[{"text":{"type":"custom","renderer":"hover_text_renderer"}}]},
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
        emitter.SetSlotNamer([](const LNode& n) {
            return n.type == "input_panel" ? "k" + std::to_string(n.index) : std::string();
        });
        const SceneDoc doc = emitter.Emit(*layout, 60, 20, EmitLayout::Chest);
        CHECK(emitter.SlotShowsHoverText("k0"));
        CHECK(!emitter.SlotShowsHoverText("k1"));
        CHECK(emitter.SlotShowsHoverText("close"));
        CHECK(HasClassAnywhere(doc.scene.nodes, "hv"));
        CHECK(!HasClassAnywhere(doc.scene.nodes, "hl"));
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
    }
    std::cout << "json chest parity ok\n";
    return 0;
}
