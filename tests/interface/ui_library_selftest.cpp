#include "client/ui/JsonUi.hpp"
#include "../support/TempDirectory.hpp"
#include <gtest/gtest.h>
#include <future>
#include "client/systems/text/FormatColors.hpp"
#include <filesystem>
#include <fstream>
#include <iostream>
#include "client/systems/resources/OverlayStack.hpp"
#include "client/systems/sprites/UiImagePath.hpp"

using namespace perlin::ui;
namespace fs = std::filesystem;
class UiLibraryTest : public testing::Test {
protected:
    UiLibraryTest() {
        fs::create_directories(dir / "base");
        fs::create_directories(dir / "pack");
    }

    const perlin::test::TempDirectory sandbox;
    const fs::path& dir = sandbox.Path();
};

TEST_F(UiLibraryTest, MaterialsPublishTheirFormatColors) {
    // Background building must not publish global color overrides before commit.
    std::ofstream(dir / "base/_global_variables.json") << R"({
        "$a_color_format":[1,0,0],
        "$b_color_format":[0,0.5,1],
        "$c_color_format":[-4,17.5,300],
        "$d_color_format":[1,"invalid",0],
        "$e_color_format":[1,0],
        "$i_color_format":[0,1,0],
        "$material_iron_color":[12,34,56]
    })";
    SetFormatColorOverrides({{'a', 0x112233u}});
    auto candidate = std::async(std::launch::async, [dir = dir] {
        auto lib = std::make_unique<UiLibrary>();
        lib->DeferFormatColors();
        lib->SetRoots({(dir / "base").string()});
        lib->Scan();
        lib->GlobalVariables();
        return lib;
    });
    auto prepared = candidate.get();
    uint32_t rgb = 0;
    EXPECT_TRUE(FormatColorOverride('a', rgb));
    EXPECT_EQ(rgb, 0x112233u);
    prepared->PublishFormatColors();
    EXPECT_TRUE(FormatColorOverride('a', rgb));
    EXPECT_EQ(rgb, 0xff0000u);
    EXPECT_TRUE(FormatColorOverride('B', rgb)) << "format color conversion or material precedence regression";
    EXPECT_EQ(rgb, 0x0080ffu);
    EXPECT_TRUE(FormatColorOverride('c', rgb));
    EXPECT_EQ(rgb, 0x0012ffu);
    EXPECT_FALSE(FormatColorOverride('d', rgb));
    EXPECT_FALSE(FormatColorOverride('e', rgb));
    EXPECT_TRUE(FormatColorOverride('i', rgb));
    EXPECT_EQ(rgb, 0x0c2238u);
}

TEST_F(UiLibraryTest, PacksMergeIntoTheLibrary) {
    std::ofstream(dir / "base/hud_screen.json")
        << R"({"namespace":"hud","hud_screen":{"type":"panel","size":[100,100],"controls":[{"sidebar":{"type":"label","text":"original"}}]}})";

    std::ofstream(dir / "pack/hud_screen.json")
        << R"({"root_panel/sidebar":{"ignored":true},"hud_screen":{"marker":"pack-loaded"}})";
    std::ofstream(dir / "pack/late.json")
        << "{\"padding\":\"" << std::string(5000, 'x')
        << R"(","namespace":"late","screen":{"type":"label","text":"late-loaded"}})";
    UiLibrary library;
    library.SetRoots({(dir / "pack").string(), (dir / "base").string()});
    BuildReport report;
    EXPECT_TRUE(library.Scan());
    auto tree = BuildTree(library, "hud.hud_screen", {}, report);
    ASSERT_TRUE(tree);
    EXPECT_EQ(tree->type, "panel");
    EXPECT_EQ(tree->children.size(), 1);
    const perlin::json::Value* marker = tree->props.Find("marker");
    ASSERT_TRUE(marker);
    EXPECT_EQ(marker->StringOr(""), "pack-loaded");
    const auto* nested = library.Nested("hud");
    ASSERT_TRUE(nested);
    EXPECT_TRUE(nested->count("root_panel"));
    EXPECT_TRUE(library.Has("late"));
    EXPECT_TRUE(library.DefinedBefore("hud", 1));
    EXPECT_TRUE(report.missingControls.empty());
}

TEST_F(UiLibraryTest, PackHudReplacesTheJavaDefaults) {
    fs::create_directories(dir / "defaults");
    std::ofstream(dir / "base/title.json")
        << R"({"namespace":"hud","hud_title_text":{"type":"panel","marker":"native"}})";
    std::ofstream(dir / "defaults/_perlin_java.json")
        << R"({"namespace":"hud","hud_title_text":{"marker":"java"}})";
    UiLibrary packHud;
    packHud.SetRoots({(dir / "pack").string(), (dir / "defaults").string(), (dir / "base").string()});
    EXPECT_TRUE(packHud.Scan());
    packHud.PreservePackHud(true);
    const auto* native = packHud.Find("hud", "hud_title_text");
    ASSERT_TRUE(native);
    EXPECT_EQ(native->json->Find("marker")->StringOr(""), "native");
    UiLibrary javaHud;
    javaHud.SetRoots({(dir / "defaults").string(), (dir / "base").string()});
    EXPECT_TRUE(javaHud.Scan());
    const auto* java = javaHud.Find("hud", "hud_title_text");
    ASSERT_TRUE(java);
    EXPECT_EQ(java->json->Find("marker")->StringOr(""), "java");
}

TEST_F(UiLibraryTest, SlotsOfAPackStayBesideTheHotbar) {
    const std::string name = "centered_gui_elements_at_bottom_middle";
    const auto offset = [&](const std::string& pack) {
        const std::vector<std::string> server{(dir / pack).string()};
        UiLibrary library;
        library.SetRoots({server[0], (dir / "defaults").string(), (dir / "base").string()});
        EXPECT_TRUE(library.Scan());
        library.PreservePackHud(false, DrawsBesideTheHotbar(server));
        BuildReport report;
        const auto tree = BuildTree(library, "hud." + name, {}, report);
        const auto* moved = tree ? tree->props.Find("offset") : nullptr;
        return moved ? moved->ArrayOrEmpty()[1].NumberOr() : 0.0;
    };
    for (const char* folder : {"defaults", "slots/parts", "icons", "plain"})
        fs::create_directories(dir / folder);
    std::ofstream(dir / "base/centered.json")
        << R"({"namespace":"hud",")" << name << R"(":{"type":"panel","size":[180,50]}})";
    std::ofstream(dir / "defaults/_perlin_java.json")
        << R"({"namespace":"hud",")" << name << R"(":{"modifications":[],"offset":[0,2]}})";
    std::ofstream(dir / "slots/parts/strip.json")
        << R"({"namespace":"strip","slot":{"type":"image","texture":"textures/ui/hotbar_8"}})";
    std::ofstream(dir / "plain/strip.json")
        << R"({"namespace":"strip","slot":{"type":"image","texture":"textures/ui/slot"}})";
    std::ofstream(dir / "icons/hud_screen.json")
        << R"({"namespace" : "hud","icons":{"type":"label","anchor_from" : "bottom_middle","offset":[108,-11]}})";
    std::ofstream(dir / "plain/form.json")
        << R"({"namespace":"server_form","button":{"type":"panel","anchor_from":"bottom_middle"}})";
    EXPECT_EQ(offset("slots"), 0.0);
    EXPECT_EQ(offset("icons"), 0.0);
    EXPECT_EQ(offset("plain"), 2.0) << "the hotbar left its Java place without a reason";
}

TEST_F(UiLibraryTest, FactoriesCompileOnFirstUse) {
    // Factory controls see request variables and the owner's factory_variables, not its other variables.
    std::ofstream(dir / "pack/factory.json")
        << R"({"namespace":"factory","screen":{"type":"panel","$local":"scoped","factory":{"name":"rows","factory_variables":["$local"],"control_ids":{"a":"cell@factory.cell","b":"cell@factory.cell","unused":"factory.unused"}}},"cell":{"type":"label","text":"$local"},"unused":{"type":"panel","controls":[{"missing@factory.missing":{}}]}})";
    UiLibrary lib2;
    lib2.SetRoots({(dir / "pack").string()});
    lib2.Scan();
    BuildReport lazyReport;
    auto lazy = BuildTree(lib2, "factory.screen", {}, lazyReport, true);
    ASSERT_TRUE(lazy);
    EXPECT_EQ(lazyReport.nodes, 1);
    ASSERT_EQ(lazy->factoryControls.size(), 3);
    auto& a = lazy->factoryControls[0];
    auto& b = lazy->factoryControls[1];
    auto& unused = lazy->factoryControls[2];
    ASSERT_TRUE(a.deferred);
    EXPECT_EQ(a.deferred, b.deferred);
    ASSERT_TRUE(unused.deferred);
    EXPECT_FALSE(unused.deferred->attempted);
    auto first = CompileFactory(lib2, *a.deferred, lazyReport);
    auto again = CompileFactory(lib2, *b.deferred, lazyReport);
    ASSERT_TRUE(first);
    EXPECT_EQ(first, again);
    ASSERT_TRUE(first->props.Find("text"));
    EXPECT_EQ(first->props.Find("text")->StringOr(""), "scoped");
    EXPECT_EQ(lazyReport.nodes, 2);
    EXPECT_TRUE(lazyReport.missingControls.empty());
    EXPECT_FALSE(unused.deferred->attempted);
}

TEST(UiLibrary, OverlayStacksOnlyGrow) {
    using perlin::CanAppendOverlayStack;
    EXPECT_TRUE(CanAppendOverlayStack({}, {"a", "b"}));
    EXPECT_TRUE(CanAppendOverlayStack({"a", "b"}, {"a", "b", "c"}));
    EXPECT_FALSE(CanAppendOverlayStack({"a", "b"}, {"x", "y"}));
    EXPECT_FALSE(CanAppendOverlayStack({"a", "b"}, {"b", "a"}));
    EXPECT_FALSE(CanAppendOverlayStack({"a", "b"}, {"a"}));
}

TEST(UiLibrary, ImageCandidates) {
    const auto flatTexture = [](std::string_view name) {
        const char* path = FlatBlockItemTexture(name);
        return std::string_view(path ? path : "");
    };
    EXPECT_EQ(UiImageCandidates("textures/ui/icon"),
              (std::vector<std::string>{"textures/ui/icon.png", "textures/ui/icon.tga",
                                        "textures/ui/icon.jpg", "textures/ui/icon.jpeg"}));
    EXPECT_EQ(UiImageCandidates("textures/ui/Icon.JPG"),
              (std::vector<std::string>{"textures/ui/Icon.JPG", "textures/ui/icon.jpg"}));
    EXPECT_EQ(UiImageCandidates("Pack\\\\Icon.png"),
              (std::vector<std::string>{"Pack//Icon.png", "Pack/icon.png"}));
    EXPECT_EQ(UiImageCandidates(".png").size(), size_t{4}) << "a name without a stem has no ending";
    EXPECT_TRUE(UiImageCandidates("../outside").empty());
    EXPECT_TRUE(UiImageCandidates("textures/../outside").empty());
    EXPECT_EQ(SpawnEggTextureKey("zombie_pigman_spawn_egg"), "spawn_egg_zombified_piglin");
    EXPECT_EQ(SpawnEggTextureKey("zombified_piglin_spawn_egg"), "spawn_egg_zombified_piglin");
    EXPECT_EQ(SpawnEggTextureKey("tropical_fish_spawn_egg"), "spawn_egg_tropicalfish");
    EXPECT_EQ(SpawnEggTextureKey("zombie_spawn_egg"), "spawn_egg_zombie");
    EXPECT_TRUE(SpawnEggTextureKey("spyglass").empty());
    EXPECT_EQ(flatTexture("glass_pane"), "textures/blocks/glass");
    EXPECT_EQ(flatTexture("light_gray_stained_glass_pane"), "textures/blocks/glass_silver");
    EXPECT_EQ(flatTexture("red_stained_glass_pane"), "textures/blocks/glass_red");
}

TEST_F(UiLibraryTest, DynamicControlsInheritTheirTemplate) {
    std::ofstream(dir / "pack/dynamic.json")
        << R"({"namespace":"dynamic","screen":{"type":"panel","$control":"button@dynamic.template","controls":[{"$control":{"size":[21,22]}}]},"template":{"type":"button","marker":"inherited","controls":[{"label":{"type":"label","text":"Play"}}]}})";
    UiLibrary lib3;
    lib3.SetRoots({(dir / "pack").string()});
    lib3.Scan();
    BuildReport dynamicReport;
    auto dynamic = BuildTree(lib3, "dynamic.screen", {}, dynamicReport, true);
    ASSERT_TRUE(dynamic);
    ASSERT_EQ(dynamic->children.size(), 1);
    const auto& button = *dynamic->children[0];
    EXPECT_EQ(button.name, "button");
    EXPECT_EQ(button.type, "button");
    ASSERT_TRUE(button.props.Find("marker"));
    EXPECT_EQ(button.props.Find("marker")->StringOr(""), "inherited");
    EXPECT_EQ(button.children.size(), 1);
    EXPECT_TRUE(dynamicReport.missingControls.empty());
}

TEST_F(UiLibraryTest, BindingsReplaceTheInheritedOnes) {
    std::ofstream(dir / "pack/bindings.json")
        << R"({"namespace":"binding_override","base":{"type":"label","bindings":[{"binding_name":"#old"}]},"clear@binding_override.base":{"bindings":[]},"replace@binding_override.base":{"bindings":[{"binding_name":"#new"}]},"keep@binding_override.base":{}})";
    UiLibrary lib4;
    lib4.SetRoots({(dir / "pack").string()});
    lib4.Scan();
    BuildReport bindingReport;
    auto clear = BuildTree(lib4, "binding_override.clear", {}, bindingReport);
    auto replace = BuildTree(lib4, "binding_override.replace", {}, bindingReport);
    auto keep = BuildTree(lib4, "binding_override.keep", {}, bindingReport);
    ASSERT_TRUE(clear);
    EXPECT_TRUE(clear->bindings.empty());
    ASSERT_TRUE(replace);
    ASSERT_EQ(replace->bindings.size(), 1);
    EXPECT_EQ(replace->bindings[0].Find("binding_name")->StringOr(""), "#new");
    ASSERT_TRUE(keep);
    EXPECT_EQ(keep->bindings.size(), 1);
}
