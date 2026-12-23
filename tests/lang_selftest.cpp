#include "client/screen/screens/inventory/InventoryBindings.hpp"
#include "client/systems/i18n/Lang.hpp"
#include "client/systems/text/ChatFormat.hpp"
#include "util/FileIo.hpp"

#include <cstdio>
#include <algorithm>
#include <string>
#include <unordered_map>

using perlin::i18n::Lang;

static int failures = 0;
#define CHECK(c)                                                                                             \
    do {                                                                                                     \
        if (!(c)) {                                                                                          \
            std::printf("FAIL line %d: %s\n", __LINE__, #c);                                                 \
            failures++;                                                                                      \
        }                                                                                                    \
    } while (0)

static void CheckChatFormatting() {
    using perlin::ui::FormatRawText;
    using perlin::ui::FormatTextPacket;

    Lang::Get().LoadFromText("chat.type.text=<%s> %s\n"
                             "commands.message.display.incoming=%2$s from %1$s\n"
                             "chat.type.announcement=[%s] %s\n"
                             "perlin.chat.server=Server\n"
                             "status=%2$s %% %s %d\n"
                             "name=Player\n");

    // Exercise the wire values independently of the generated enum.
    CHECK(FormatTextPacket(1, true, "", "%name", {}) == "%name");
    CHECK(FormatTextPacket(1, false, "A", "B", {}) == "<A> B");
    CHECK(FormatTextPacket(2, false, "", "status", {"%name", "B"}) == "B % Player %d");
    CHECK(FormatTextPacket(7, false, "A", "B", {}) == "B from A");
    CHECK(FormatTextPacket(8, false, "", "B", {}) == "[Server] B");
    const std::string raw = R"({"rawtext":["prefix ",{"translate":"status","with":{"rawtext":["A","B"]}}]})";
    for (int type : {9, 10, 11})
        CHECK(FormatTextPacket(type, false, "", raw, {}) == "prefix B % A %d");
    CHECK(FormatTextPacket(257, false, "A", "B", {}) == "B");
    CHECK(FormatTextPacket(-1, true, "", "%name", {}) == "Player");
    CHECK(FormatRawText("[invalid") == "[invalid");
    CHECK(FormatRawText(R"({"text":"A","score":{"name":"B"},"selector":"C"})") == "ABC");
}

static void CheckInventoryLayout() {
    using perlin::ui::InventoryLayout;
    using perlin::ui::InventoryLayoutFlag;

    CHECK(InventoryLayoutFlag("#is_survival_layout", InventoryLayout::Survival) == true);
    CHECK(InventoryLayoutFlag("#is_creative_layout", InventoryLayout::Survival) == false);
    CHECK(InventoryLayoutFlag("#is_recipe_book_layout", InventoryLayout::Survival) == false);
    CHECK(InventoryLayoutFlag("#is_recipe_book_layout", InventoryLayout::RecipeBook) == true);
    CHECK(InventoryLayoutFlag("#is_creative_layout", InventoryLayout::RecipeBook) == false);
    CHECK(!InventoryLayoutFlag("#unknown", InventoryLayout::Survival).has_value());
}

static void CheckInventoryHoverText() {
    Lang::Get().LoadFromText("name=Player\n");
    using perlin::ui::HudItem;
    using perlin::ui::InventoryHoverText;

    HudItem item;
    item.name = "minecraft:stick";
    CHECK(InventoryHoverText(item, "Stick").empty());
    item.count = 1;
    CHECK(InventoryHoverText(item, "Stick") == "Stick");
    item.customName = "§6Wand";
    item.lore = {"§rFirst", "", R"({"rawtext":[{"translate":"name"},{"text":"!"}]})"};
    CHECK(InventoryHoverText(item, "Stick") == "§6Wand\n§5§o§rFirst\n§5§o\n§5§oPlayer!");
    item.lore = {"{not JSON", R"({"text":"literal"})"};
    CHECK(InventoryHoverText(item, "Stick") == "§6Wand\n§5§o{not JSON\n§5§o{\"text\":\"literal\"}");

    const auto signature = [](const HudItem& first, const HudItem& second) {
        std::string result;
        AppendInventoryTextSignature(result, first);
        AppendInventoryTextSignature(result, second);
        return result;
    };
    HudItem other = item;
    other.lore[0] = "{new data";
    CHECK(signature(item, other) != signature(other, item));
    other = item;
    other.customName = "§6Book";
    CHECK(signature(item, other) != signature(other, item));
    item.lore = {"ab", "c"};
    other = item;
    other.lore = {"a", "bc"};
    CHECK(signature(item, other) != signature(other, item));
}

int main(int argc, char** argv) {
    CheckChatFormatting();
    CheckInventoryLayout();
    CheckInventoryHoverText();
    CHECK(Lang::Format("%s joined the game", {"Steve"}) == "Steve joined the game");
    CHECK(Lang::Format("%2$s then %1$s", {"a", "b"}) == "b then a");
    CHECK(Lang::Format("Downloading packs %1", {"1/2"}) == "Downloading packs 1/2");
    CHECK(Lang::Format("%1 of %3", {"a"}) == "a of %3");
    CHECK(Lang::Format("100%% of %d", {"5"}) == "100% of 5");
    CHECK(Lang::Format("%s and %s", {"x"}) == "x and ");

    std::unordered_map<std::string, std::string> map;
    Lang::Parse("\xEF\xBB\xBF## comment\r\na.b=Hello\t# note\r\nc=d=e\r\n", map);
    CHECK(map["a.b"] == "Hello");
    CHECK(map["c"] == "d=e");

    Lang& lang = Lang::Get();
    lang.LoadFromText("hello=Hallo\n", "hello=Hello\nonly.english=Only\n");
    CHECK(lang.Tr("hello") == "Hallo");
    CHECK(lang.Tr("only.english") == "Only");
    CHECK(lang.Tr("missing.key") == "missing.key");
    CHECK(lang.Has("hello") && !lang.Has("missing.key"));

    if (argc > 1) {
        const std::string contents = perlin::file::Read(std::string(argv[1]) + "/localization/en_US.json");
        CHECK(!contents.empty());
        std::unordered_map<std::string, std::string> shipped;
        CHECK(Lang::ParseJson(contents, shipped));
        CHECK(shipped.size() >= 341);
        CHECK(!Lang::ParseJson(R"({"menu.game":"changed","bad":42})", shipped));
        CHECK(shipped.at("menu.game") == "Game Menu");
        CHECK(!Lang::ParseJson("[]", shipped));
        CHECK(!Lang::ParseJson("{", shipped));
        lang.Configure("", "", "en_US");
        CHECK(perlin::i18n::TrHeading("options.language", "Language") == "Language");
        CHECK(lang.Tr("options.language") == "Language...");
        CHECK(lang.Tr("perlin.shaders.applyChanges") == "Apply Changes");
        CHECK(lang.Tr("perlin.options.fieldOfView") == "Field of View");
        CHECK(lang.Tr("perlin.debug.block", {"1", "2", "3"}) == "Block: 1 2 3");
        CHECK(lang.Tr("perlin.debug.memory", {"50", "10", "20"}) == "RAM: 50% 10/20MB");
        CHECK(lang.Tr("perlin.debug.vram", {"300", "200", "100"}) ==
              "VRAM: 300MB (200MB dedicated, 100MB shared)");
        CHECK(lang.Tr("perlin.title.fps", {"60"}) == "60 FPS");
        CHECK(lang.Tr("perlin.disconnect.lost") == "Connection Lost");
        CHECK(lang.Tr("perlin.disconnect.lost_reason") == "The connection to the server was lost.");
        CHECK(lang.Tr("perlin.disconnect.rejoin") == "Rejoin");
        for (const auto& [k, v] : shipped)
            if (v.empty()) {
                std::printf("empty value for %s\n", k.c_str());
                failures++;
            }
    }
    if (argc > 2) {
        const std::string fixtures = argv[2];
        lang.Configure(fixtures, fixtures, "xx_TEST");
        CHECK(lang.Tr("menu.game") == "Native menu");
        CHECK(lang.Tr("perlin.chat.server") == "Local server");
        CHECK(lang.Tr("perlin.chat.preview_player") == "User player");
        CHECK(lang.Tr("perlin.disconnect.rejoin") == "Rejoin");
        const auto available = lang.Languages();
        CHECK(std::ranges::count(available, "xx_TEST", &perlin::i18n::LanguageInfo::code) == 1);
        const auto version = lang.Version();
        lang.Configure(fixtures, fixtures, "xx_TEST");
        CHECK(lang.Version() == version);
        lang.Configure(fixtures, fixtures, "../invalid");
        CHECK(lang.Language() == "en_US");
        CHECK(lang.Tr("perlin.chat.server") == "Server");
    }
    std::printf(failures ? "lang_selftest FAILED (%d)\n" : "lang_selftest ok\n", failures);
    return failures ? 1 : 0;
}
