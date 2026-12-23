#ifdef NDEBUG
#undef NDEBUG
#endif
#include "client/ui/ChatLog.hpp"
#include "client/ui/ChatRows.hpp"
#include "client/ui/ChatMentions.hpp"
#include "client/ui/TextEdit.hpp"
#include "client/systems/text/McFont.hpp"
#include "client/systems/text/FormatCodes.hpp"
#include <cassert>
#include <iostream>
#include <string>
#include <vector>
using namespace perlin;
using namespace perlin::ui;
static auto key(int k, bool ctrl = false, bool shift = false) {
    return InputManager::Typed{false, k, ctrl, shift};
}
static auto ch(int c) {
    return InputManager::Typed{true, c};
}
namespace {
    void CheckMentions(const std::vector<std::string>& players) {
        const auto all = mentions::Complete("@", 1, players);
        assert(all.values.front() == "@here");
        assert(all.values.size() == 6);
        assert(mentions::Complete("hello @ali", 10, players).values.size() == 2);
        assert(mentions::Complete("@Alice S", 8, players).values == std::vector<std::string>{"@Alice Smith"});
        assert(mentions::Complete("mail a@ali", 10, players).values.empty());
        assert(mentions::Complete("https://x/@ali", 14, players).values.empty());
        assert(mentions::Complete("/tp @", 5, players).values.empty());
        assert(mentions::Complete("hi @nobody", 10, players).values.empty());
        assert(mentions::MatchAt("hi @Alice!", 3, "alice") == 6);
        assert(mentions::MatchAt("hi @Alice2", 3, "alice") == 0);
        assert(mentions::MatchAt("hi @Alice Smith", 3, "Alice Smith") == 12);
        assert(mentions::MatchAt("@here", 0, "other") == 5);
        assert(mentions::MatchAt("@Alice\xC2\xA7"
                                 "r!",
                                 0, "Alice") == 6);
        assert(mentions::MatchAt("x\xC2\xA7"
                                 "a@Alice",
                                 4, "Alice") == 0);
        assert(mentions::ReplacementEnd("hi @Alice then", 3, 6, "@Alice") == 9);
        assert(mentions::ReplacementEnd("@Jean \xC3\x89", 0, 6, "@Jean \xC3\x89") == 8);
    }

    void CheckImageRows() {
        Node message;
        auto panel = std::make_unique<Node>();
        panel->type = "panel";
        std::string error;
        assert(json::Value::Parse(R"({"visible":false,"size":["100% - 3px",9]})", panel->props, error));
        json::Value bindings;
        assert(json::Value::Parse(R"UI([
            {"binding_name":"#chat_text","binding_type":"collection","binding_name_override":"#text",
             "binding_collection_name":"chat_text_grid","binding_condition":"once"},
            {"binding_type":"view","source_property_name":"(('%.3s' * #text) = '\uE001')",
             "target_property_name":"#visible"}])UI",
                                  bindings, error));
        panel->bindings = bindings.ArrayOrEmpty();
        auto image = std::make_unique<Node>();
        image->type = "image";
        assert(
            json::Value::Parse(R"({"texture":"textures/ui/line","size":["100%",3]})", image->props, error));
        panel->children.push_back(std::move(image));
        message.children.push_back(std::move(panel));
        ChatLog rows;
        HudState state;
        rows.SetLayout({.width = 80});
        const std::string marker = "\uE001" + std::string(100, 'W');
        rows.AddMessage(marker, 1);
        rows.SetChatPresentation({}, TakeChatRows(message));
        rows.Fill(state, 1, 0);
        assert(state.rawChat.front().text == marker);
        assert(state.chatLines.size() == 1 && state.chatLines.front().text.empty());
        const auto& line = state.chatLines.front().image;
        assert(line.texture == "textures/ui/line" && line.width == 77 && line.height == 3 && line.y == 3);
        rows.SetLayout({.width = 120});
        rows.AddMessage("x\uE001", 2);
        rows.Fill(state, 2, 0);
        assert(state.chatLines.size() == 2 && state.chatLines[1].image.width == 117);
        assert(state.chatLines[0].text == "x\uE001" && state.chatLines[0].image.texture.empty());
        rows.SetChatPresentation({});
        rows.Fill(state, 2, 0);
        assert(state.chatLines.size() > 2 && state.chatLines[1].image.texture.empty());
    }

    void CheckHoverRows() {
        McFont::Instance().UseBuiltin();
        Node message;
        auto label = std::make_unique<Node>();
        label->type = "label";
        std::string error;
        json::Value bindings;
        assert(json::Value::Parse(R"({"visible":false,"text":"#hp_display"})", label->props, error));
        assert(json::Value::Parse(R"UI([
            {"binding_name":"#text"},
            {"binding_type":"view","source_property_name":"(('%.1s' * #text) = '\u0001')","target_property_name":"#visible"},
            {"binding_type":"view","source_property_name":"('§rLead ')","target_property_name":"#hp_lead"},
            {"binding_type":"view","source_property_name":"('§aMoney Income')","target_property_name":"#hp_text"},
            {"binding_type":"view","source_property_name":"(#hp_lead + #hp_text + '§r!')","target_property_name":"#hp_display"},
            {"binding_type":"view","source_property_name":"('§rBreakdown\n§a42')","target_property_name":"#hp_hover"},
            {"binding_type":"view","source_property_name":"('/gang')","target_property_name":"#hp_command"},
            {"binding_type":"view","source_property_name":"#visible","target_property_name":"#hp_has_command"},
            {"binding_type":"view","source_property_name":"#visible","target_property_name":"#hp_has_hover"}])UI",
                                  bindings, error));
        label->bindings = bindings.ArrayOrEmpty();
        message.children.push_back(std::move(label));
        ChatLog rows;
        HudState state;
        rows.SetChatPresentation({}, TakeChatRows(message));
        rows.AddMessage("\1encoded metadata", 1);
        rows.Fill(state, 1, 0);
        assert(state.chatLines.size() == 1 && state.chatLines.front().text == "§rLead §aMoney Income§r!");
        assert(state.chatTooltip.empty());
        rows.Open("", 0);
        const auto hover = [&](float x, float y) {
            rows.DragHistory(240, x, y, false, false);
            rows.Fill(state, 1, 0);
            return state.chatTooltip;
        };
        assert(hover(5, 176).empty());
        assert(hover(5 + McFont::Instance().Width("Lead "), 176) == "§rBreakdown\n§a42");
        assert(state.chatLines.front().clicks.size() == 1 &&
               state.chatLines.front().clicks.front().command == "/gang");
        rows.SetLayout({.width = 45});
        assert(hover(5, 176) == "§rBreakdown\n§a42");
        assert(state.chatLines.size() > 1);
        assert(hover(5, 181).empty());
        rows.Close();
        rows.Fill(state, 1, 0);
        assert(state.chatTooltip.empty());
    }

    void CheckCommandRows() {
        // A pack's button over a line is an edit box that types a command and a line break in chat.
        McFont::Instance().UseBuiltin();
        const auto node = [](const char* type, const char* props, const char* bindings) {
            auto result = std::make_unique<Node>();
            result->type = type;
            std::string error;
            json::Value list;
            assert(json::Value::Parse(props, result->props, error));
            assert(json::Value::Parse(bindings, list, error));
            result->bindings = list.ArrayOrEmpty();
            return result;
        };
        Node message;
        message.children.push_back(node("label", R"({"text":"#shown"})", R"UI([
            {"binding_name":"#text"},
            {"binding_type":"view","source_property_name":"(not ((#text - '#run') = #text))","target_property_name":"#visible"},
            {"binding_type":"view","source_property_name":"(#text - '#run')","target_property_name":"#shown"}])UI"));
        auto box = node("edit_box", R"({"text_box_name":"#message_text_box","text_control":"typed"})", R"UI([
            {"binding_name":"#text"},
            {"binding_type":"view","source_property_name":"(not ((#text - '#run') = #text))","target_property_name":"#visible"}])UI");
        auto typed = node("label", R"({"text":"#typed","property_bag":{"#typed":"/custom\r\n"}})", "[]");
        typed->name = "typed";
        box->children.push_back(std::move(typed));
        box->children.push_back(node("panel", R"({"property_bag":{"#hover_text":"Run /custom"}})", "[]"));
        message.children.push_back(std::move(box));
        ChatLog rows;
        HudState state;
        rows.SetChatPresentation({}, TakeChatRows(message));
        rows.AddMessage("Open rooms#run", 1);
        rows.AddMessage("Hello", 1);
        rows.Open("", 0);
        rows.DragHistory(240, 5, 167, false, false);
        rows.Fill(state, 1, 0);
        assert(state.chatLines.size() == 2 && state.chatLines[0].clicks.empty());
        const auto& line = state.chatLines[1];
        assert(line.text == "Open rooms" && line.clicks.size() == 1 && line.clicks[0].command == "/custom");
        assert(line.clicks[0].w >= McFont::Instance().Width("Open rooms"));
        assert(state.chatTooltip == "Run /custom");
    }

    void CheckClipboardFiltering() {
        TextEdit editor;
        std::string name = "Steve";
        TextLimits limits{.maxBytes = 5, .maxChars = 5, .accept = [](uint32_t c) {
                              return c != ' ';
                          }};
        editor.Apply(key('A', true), name, limits);
        editor.Apply(ch(' '), name, limits);
        assert(name == "Steve");
        std::string clip = "   ";
        TextEdit::SetClipboard(
            [&] {
                return clip;
            },
            {});
        editor.Apply(key('V', true), name, limits);
        assert(name == "Steve");
        clip = " A lex ";
        editor.Apply(key('V', true), name, limits);
        assert(name == "Alex");
        editor.Apply(key('Z', true), name, limits);
        assert(name == "Steve");
        TextEdit::SetClipboard({}, {});
    }

    void CheckSessionHistory() {
        ChatLog session;
        HudState state;
        session.Open("/", 0);
        assert(session.Type({ch('t'), ch('p'), key(Key::Enter)}, 0).text == "/tp");
        session.Close();
        session.AddMessage("Server A", 1);
        session.Open("", 20);
        assert(session.Type({ch('T'), ch('t'), ch('/'), key(Key::Enter)}, 0).text == "Tt/");
        session.Close();
        session.Open("", 30);
        session.Fill(state, 500, 30);
        assert(state.chatLines.size() == 1 && state.chatLines.front().text == "Server A");
        session.Close();
        session.Clear();
        session.AddMessage("Server B", 500);
        session.Open("", 40);
        session.Fill(state, 500, 40);
        assert(state.chatLines.size() == 1 && state.chatLines.front().text == "Server B");
        assert(state.rawChat.size() == 1 && state.rawChat.front().text == "Server B");
    }

    void CheckChatClocks() {
        ChatLog chat;
        HudState hud;
        chat.AddMessage("earlier", 10);
        chat.Fill(hud, 190, 0);
        assert(hud.chatLines.size() == 1 && hud.chatLines.front().alpha == 1.0f);
        chat.Fill(hud, 200, 0);
        assert(hud.chatLines.size() == 1 && hud.chatLines.front().alpha == 0.25f);
        chat.Fill(hud, 210, 0);
        assert(hud.chatLines.empty() && hud.rawChat.size() == 1 && hud.rawChat.front().age == 10.0);
        chat.Fill(hud, 1210, 0);
        assert(hud.rawChat.size() == 1 && hud.rawChat.front().age == 60.0);
        chat.Fill(hud, 1211, 0);
        assert(hud.rawChat.empty());
        chat.Open("", 100);
        chat.Fill(hud, 9, 399);
        assert(hud.rawChat.empty() && hud.chatLines.size() == 1 && hud.chatCaretVisible);
        chat.Fill(hud, 9, 400);
        assert(!hud.chatCaretVisible);
        chat.Fill(hud, 9, 700);
        assert(hud.chatCaretVisible);
        chat.Close();
    }

    void CheckRichActions() {
        ChatLog chat;
        HudState hud;
        chat.AddRichMessage({"www.example.org", {{0, 15, "/action"}}, {1, 2}}, 0);
        chat.SetLayout({.width = 38});
        chat.Fill(hud, 0, 0);
        assert(hud.chatLines.size() > 1);
        for (const auto& line : hud.chatLines) {
            assert(line.clicks.size() == 1 && line.clicks.front().command == "/action");
        }
        chat.AddRichMessage({.signature = {1, 3}, .deleted = true}, 1);
        assert(!chat.RecentLines(1).empty());
        chat.AddRichMessage({.signature = {1, 2}, .deleted = true}, 2);
        chat.Fill(hud, 2, 0);
        assert(hud.rawChat.empty() && hud.chatLines.empty());
    }

    void CheckHoveredText() {
        ChatLog chat;
        HudState hud;
        const auto shown = std::make_shared<const java::ChatHover>(java::ChatHover{"\xC2\xA7"
                                                                                   "cOne\nTwo"});
        chat.AddRichMessage({"Steve joined", {{0, 5, "", shown, "Steve"}}}, 0);
        const auto point = [&](float x) {
            chat.DragHistory(240, x, 176, false, false);
            chat.Fill(hud, 0, 0);
        };
        point(6);
        assert(!chat.HoveredAction() && hud.chatTooltip.empty()); // only an open chat reacts
        chat.Open("hi ", 0);
        point(6);
        assert(hud.chatTooltip == "\xC2\xA7"
                                  "cOne\n\xC2\xA7"
                                  "cTwo");
        assert(hud.chatLines.size() == 1 && hud.chatLines[0].clicks.empty());
        chat.Insert(chat.HoveredAction()->insertion);
        point(200);
        assert(!chat.HoveredAction() && hud.chatTooltip.empty() && hud.chatInput == "hi Steve");
        chat.Insert(std::string(ChatLog::kMaxInput, 'x'));
        point(200);
        assert(hud.chatInput == "hi Steve");

        // Each line of a message is a row, and a click works on the rows it covers.
        ChatLog lines;
        lines.AddRichMessage({"\xC2\xA7"
                              "aInvite\n\nClick here\n",
                              {{11, 21, "java:run:/join"}}},
                             0);
        lines.Fill(hud, 0, 0);
        assert(hud.chatLines.size() == 3 && hud.chatLines[2].text == "\xC2\xA7"
                                                                     "aInvite");
        assert(hud.chatLines[0].text == "\xC2\xA7"
                                        "aClick here" &&
               hud.chatLines[0].clicks.size() == 1 && hud.chatLines[2].clicks.empty());
    }

    void CheckCompletionAndClicks(const std::vector<std::string>& players) {
        ChatLog chat;
        chat.SetPlayers(players);
        chat.SetLocalPlayer("Alice Smith");
        HudState hud;
        chat.Open("hello @ali", 0);
        chat.Fill(hud, 0, 0);
        assert(hud.chatSuggestions.size() == 2);
        assert(hud.chatSuggestStart == 6);
        assert(hud.chatColors.substr(6) == "eeee");
        chat.Type({key(Key::Tab)}, 0);
        chat.Fill(hud, 0, 0);
        assert(mentions::StartsWith(hud.chatInput, "hello @Alice"));
        const std::string first = hud.chatInput;
        chat.Type({key(Key::Tab)}, 0);
        chat.Fill(hud, 0, 0);
        assert(hud.chatInput != first);
        chat.Type({key(Key::Tab, false, true)}, 0);
        chat.Fill(hud, 0, 0);
        assert(hud.chatInput == first);
        chat.Type({key('Z', true)}, 0);
        chat.Fill(hud, 0, 0);
        assert(hud.chatInput != first);
        chat.Close();
        chat.Open("hello @", 0);
        chat.Fill(hud, 0, 0);
        assert(chat.ChooseVisibleSuggestion(0));
        auto send = chat.Type({key(Key::Enter)}, 0);
        assert(send.send && send.text == "hello @here");
        chat.Close();
        chat.Open("@Alice Smith hi", 0);
        chat.Type({key(Key::Home), key(Key::Right), key(Key::Right), key(Key::Right)}, 0);
        chat.Fill(hud, 0, 0);
        assert(hud.chatCaret == 3);
        // Choose the complete name in the middle of existing text, retaining following prose.
        size_t row = 0;
        while (row < hud.chatSuggestions.size() && hud.chatSuggestions[row] != "@Alice Smith")
            ++row;
        assert(row < hud.chatSuggestions.size());
        assert(chat.ChooseVisibleSuggestion(row));
        send = chat.Type({key(Key::Enter)}, 0);
        assert(send.text == "@Alice Smith hi");
        chat.Close();
        chat.Open("@Alice Smith hi", 0);
        chat.Type({key(Key::Home), key(Key::Right), key(Key::Right), key(Key::Right)}, 0);
        chat.Fill(hud, 0, 0);
        row = 0;
        while (row < hud.chatSuggestions.size() && hud.chatSuggestions[row] != "@Alfred")
            ++row;
        assert(row < hud.chatSuggestions.size());
        assert(chat.ChooseVisibleSuggestion(row));
        assert(chat.Type({key(Key::Enter)}, 0).text == "@Alfred hi");
        chat.Close();
        chat.Open("@al", 0);
        chat.SetPlayers({"Bobby"});
        chat.Fill(hud, 0, 0);
        assert(hud.chatSuggestions.empty());
        chat.SetPlayers({"Ally"});
        chat.Fill(hud, 0, 0);
        assert(hud.chatSuggestions == std::vector<std::string>{"@Ally"});
        chat.Close();
        chat.SetCommands({CommandInfo{"tp", "", {{CommandParam{.name = "target", .target = true}}}}});
        chat.Open("/tp @", 0);
        chat.Fill(hud, 0, 0);
        assert(std::find(hud.chatSuggestions.begin(), hud.chatSuggestions.end(), "@s") !=
               hud.chatSuggestions.end());
        assert(std::find(hud.chatSuggestions.begin(), hud.chatSuggestions.end(), "@here") ==
               hud.chatSuggestions.end());
        chat.Close();
        chat.Open(std::string(254, 'x') + " @", 0);
        chat.Fill(hud, 0, 0);
        assert(!chat.ChooseVisibleSuggestion(0));
        assert(chat.Type({key(Key::Enter)}, 0).text.size() == 256);
        chat.Close();
        const std::string line = "\xC2\xA7"
                                 "bHi @Alice Smith! @here";
        chat.AddMessage(line, 1);
        chat.Fill(hud, 1, 0);
        assert(hud.rawChat[0].text == line);
        assert(hud.chatLines[0].text.find("\xC2\xA7"
                                          "e@Alice Smith\xC2\xA7"
                                          "r\xC2\xA7"
                                          "b") != std::string::npos);
        assert(hud.chatLines[0].text.find("\xC2\xA7"
                                          "e@here") != std::string::npos);
        assert(StripFormatCodes(hud.chatLines[0].text) == StripFormatCodes(line));
        chat.AddMessage("visit https://example.com [1, 2, 3]", 2);
        chat.Open("", 0);
        chat.Fill(hud, 2, 0);
        const auto clicks = hud.chatLines[0].clicks;
        assert(!clicks.empty());
        for (int i = 0; i < 50; ++i) {
            chat.Fill(hud, 2, i);
            assert(hud.chatLines[0].clicks.size() == clicks.size());
            for (size_t j = 0; j < clicks.size(); ++j) {
                assert(hud.chatLines[0].clicks[j].x == clicks[j].x);
                assert(hud.chatLines[0].clicks[j].w == clicks[j].w);
                assert(hud.chatLines[0].clicks[j].command == clicks[j].command);
            }
        }
        McFont::Instance().UseBuiltin();
        chat.Fill(hud, 2, 0);
        assert(hud.chatLines[0].clicks.size() == clicks.size());
    }
}

int main() {
    const std::vector<std::string> players{"Alice",
                                           "Alfred",
                                           "Alice Smith",
                                           "BOB",
                                           "alice",
                                           "bad\nname",
                                           "\xC2\xA7"
                                           "aFake",
                                           "Jean \xC3\x89"};
    CheckMentions(players);
    CheckImageRows();
    CheckHoverRows();
    CheckCommandRows();
    CheckClipboardFiltering();
    CheckSessionHistory();
    CheckCompletionAndClicks(players);
    CheckChatClocks();
    CheckRichActions();
    CheckHoveredText();
    std::cout << "Chat mention and editor integration tests passed\n";
}
