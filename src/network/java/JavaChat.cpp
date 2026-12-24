#include "network/java/JavaChat.hpp"

#include <cstdlib>
#include <cmath>

namespace perlin::java {
    namespace {
        // Reads the text form of a data tag, as the hover of an item carries it. 1.8 writes the index in
        // front of each list entry, and later versions add quotes and array types.
        class TagText {
        public:
            explicit TagText(std::string_view source) : text(source) {}

            json::Value Read(int depth = 0) {
                Skip();
                if (depth > 32 || at >= text.size())
                    return Fail();
                if (text[at] == '{')
                    return Compound(depth);
                if (text[at] == '[')
                    return List(depth);
                if (text[at] == '"' || text[at] == '\'')
                    return json::Value(Quoted());
                return Plain(Word(",]}"));
            }
            bool Failed() const {
                return failed;
            }

        private:
            json::Value Fail() {
                failed = true;
                at = text.size();
                return {};
            }
            void Skip() {
                while (at < text.size() && (text[at] == ' ' || text[at] == '\n' || text[at] == '\t'))
                    ++at;
            }
            bool Take(char c) {
                Skip();
                if (at >= text.size() || text[at] != c)
                    return false;
                ++at;
                return true;
            }
            std::string Quoted() {
                const char quote = text[at++];
                std::string out;
                while (at < text.size() && text[at] != quote) {
                    if (text[at] == '\\' && at + 1 < text.size())
                        ++at;
                    out += text[at++];
                }
                if (at++ >= text.size())
                    Fail();
                return out;
            }
            std::string_view Word(std::string_view ends) {
                const size_t begin = at;
                at = std::min(text.find_first_of(ends, at), text.size());
                auto word = text.substr(begin, at - begin);
                while (word.ends_with(' '))
                    word.remove_suffix(1);
                return word;
            }
            static json::Value Plain(std::string_view word) {
                if (word == "true" || word == "false")
                    return json::Value(word == "true" ? 1.0 : 0.0);
                auto digits = word;
                if (!digits.empty() && std::string_view("bBsSlLfFdD").contains(digits.back()))
                    digits.remove_suffix(1);
                double number = 0;
                const bool whole = digits.find_first_not_of("+-.0123456789eE") == std::string_view::npos;
                if (whole && !digits.empty() && ParseNumber(digits, number))
                    return json::Value(number);
                return json::Value(std::string(word));
            }
            static bool ParseNumber(std::string_view digits, double& number) {
                // Not every standard library reads floating point with from_chars.
                const std::string copy(digits);
                char* end = nullptr;
                number = std::strtod(copy.c_str(), &end);
                return end == copy.c_str() + copy.size() && std::isfinite(number);
            }
            json::Value Compound(int depth) {
                auto out = json::Value::MakeObject();
                ++at;
                while (!Take('}')) {
                    Skip();
                    if (at >= text.size())
                        return Fail();
                    const bool quoted = text[at] == '"' || text[at] == '\'';
                    const std::string key = quoted ? Quoted() : std::string(Word(":"));
                    if (!Take(':'))
                        return Fail();
                    out.Set(key, Read(depth + 1));
                    if (!Take(',') && (at >= text.size() || text[at] != '}'))
                        return Fail();
                }
                return out;
            }
            json::Value List(int depth) {
                auto out = json::Value::MakeArray();
                ++at;
                if (at + 1 < text.size() && text[at + 1] == ';')
                    at += 2; // the type of an array
                while (!Take(']')) {
                    Skip();
                    const size_t index = text.find_first_not_of("0123456789", at);
                    if (index != std::string_view::npos && index > at && text[index] == ':')
                        at = index + 1;
                    out.Push(Read(depth + 1));
                    if (!Take(',') && (at >= text.size() || text[at] != ']'))
                        return Fail();
                }
                return out;
            }

            std::string_view text;
            size_t at = 0;
            bool failed = false;
        };

        std::string Unformatted(const json::Value& v, int depth = 0) {
            if (v.IsString() || depth > 8)
                return v.StringOrEmpty();
            std::string out;
            if (v.IsArray())
                for (const auto& part : v.ArrayOrEmpty())
                    out += Unformatted(part, depth + 1);
            if (const auto* text = v.Find("text"))
                out += text->StringOrEmpty();
            if (const auto* extra = v.Find("extra"))
                out += Unformatted(*extra, depth + 1);
            return out;
        }

        std::shared_ptr<const ChatHover> HoverItem(const json::Value& content) {
            // Up to 1.15 the whole stack is written as text. Later only its tag is.
            json::Value stack = content;
            const auto* id = content.Find("id");
            if (!id) {
                const std::string text = Unformatted(content);
                TagText reader(text);
                if (text.starts_with('{'))
                    stack = reader.Read();
                else {
                    stack = json::Value::MakeObject();
                    stack.Set("id", json::Value(text));
                }
                id = stack.Find("id");
                if (reader.Failed() || !id)
                    return nullptr;
            }
            ChatHover hover;
            hover.item =
                id->IsNumber() ? std::to_string(static_cast<int>(id->NumberOr())) : id->StringOrEmpty();
            if (const auto* damage = stack.Find("Damage"))
                hover.damage = static_cast<int>(std::clamp(damage->NumberOr(), 0.0, 32767.0));
            if (const auto* tag = stack.Find("tag")) {
                if (tag->IsString()) {
                    TagText reader(tag->StringOrEmpty());
                    hover.tag = reader.Read();
                } else
                    hover.tag = *tag;
            }
            return hover.item.empty() ? nullptr : std::make_shared<const ChatHover>(std::move(hover));
        }

        // The events a component adds to those of its parent.
        ChatAction Events(const json::Value& v, ChatAction inherited) {
            inherited.command = ClickAction(v, std::move(inherited.command));
            constexpr size_t maxInsertion = 256;
            if (const auto* insertion = v.Find("insertion"); insertion && insertion->IsString())
                inherited.insertion = insertion->StringOrEmpty().substr(0, maxInsertion);
            const auto* hover = v.Find("hoverEvent");
            const auto* kind = hover ? hover->Find("action") : nullptr;
            if (!kind)
                return inherited;
            const auto* content = hover->Find("contents");
            if (!content)
                content = hover->Find("value");
            inherited.hover.reset();
            if (!content)
                return inherited;
            // The game shows entities only with advanced tooltips.
            if (kind->StringOrEmpty() == "show_text") {
                ChatHover shown;
                ChatStyle written;
                AppendChat(*content, {}, written, shown.text, 1);
                if (!shown.text.empty())
                    inherited.hover = std::make_shared<const ChatHover>(std::move(shown));
            } else if (kind->StringOrEmpty() == "show_item")
                inherited.hover = HoverItem(*content);
            return inherited;
        }
    }

    void AppendChat(const json::Value& v, ChatStyle inherited, ChatStyle& written, std::string& out,
                    int depth, std::vector<ChatAction>* actions, ChatAction action) {
        if (depth > 32 || out.size() > 65536)
            return;
        auto literal = [&](std::string_view value, ChatStyle style) {
            if (value.empty())
                return;
            if (style != written) {
                if (Styled(written))
                    Code(out, 'r');
                WriteStyle(out, style);
                written = style;
            }
            const size_t begin = out.size();
            out += LegacyDisplayText(value, Styled(style));
            if (actions && !action.Empty() && actions->size() < 4096) {
                if (!actions->empty() && actions->back().end == begin && actions->back().SameEvents(action))
                    actions->back().end = out.size();
                else
                    actions->push_back({begin, out.size(), action.command, action.hover, action.insertion});
            }
            // Legacy formatting inside a literal can change the active style.
            if (value.find("\xc2\xa7") != std::string_view::npos) {
                Code(out, 'r');
                WriteStyle(out, style);
                written = style;
            }
        };
        if (v.IsString()) {
            literal(v.StringOrEmpty(), inherited);
            return;
        }
        if (v.IsArray()) {
            if (v.ArrayOrEmpty().empty())
                return;
            auto parent = Style(v.ArrayOrEmpty().front(), inherited);
            const auto parentAction = actions ? Events(v.ArrayOrEmpty().front(), action) : action;
            for (const auto& x : v.ArrayOrEmpty())
                AppendChat(x, parent, written, out, depth + 1, actions, parentAction);
            return;
        }
        if (!v.IsObject())
            return;
        const auto style = Style(v, inherited);
        if (actions)
            action = Events(v, std::move(action));
        if (auto* text = v.Find("text"); text && text->IsString())
            literal(text->StringOrEmpty(), style);
        if (auto* translate = v.Find("translate"); translate && translate->IsString()) {
            const auto* args = v.Find("with");
            const auto arg = [&](size_t i) {
                if (args && args->IsArray() && i < args->ArrayOrEmpty().size())
                    AppendChat(args->ArrayOrEmpty()[i], style, written, out, depth + 1, actions, action);
            };
            const auto key = std::string_view(translate->StringOrEmpty());
            struct Template {
                std::string_view key, pattern;
            };
            static constexpr Template messages[] = {
                {"chat.type.text", "<%s> %s"},
                {"chat.type.announcement", "[%s] %s"},
                {"tile.bed.notValid", "Your home bed was missing or obstructed"},
                {"tile.bed.noSleep", "You can only sleep at night"},
                {"tile.bed.notSafe", "You may not rest now, there are monsters nearby"},
                {"tile.bed.occupied", "This bed is occupied"},
                {"chat.type.emote", "* %s %s"},
                {"chat.type.admin", "[%s: %s]"},
                {"commands.generic.permission", "You do not have permission to use this command."},
                {"commands.generic.notFound", "Unknown command"},
                {"commands.generic.player.notFound", "Player not found"},
                {"commands.generic.usage", "Usage: %s"},
                {"command.unknown.command", "Unknown or incomplete command"},
                {"command.unknown.argument", "Incorrect argument for command"},
                {"command.context.parse_error", "%s at position %s: %s"},
                {"command.context.here", "<--[HERE]"},
                {"commands.op.success", "Made %s a server operator"},
                {"commands.op.failed", "That player is already a server operator"},
                {"commands.deop.success", "Removed operator status from %s"},
                {"commands.deop.failed", "That player is not a server operator"},
                {"commands.gamemode.success.self", "Set own game mode to %s"},
                {"commands.gamemode.success.other", "Set %s's game mode to %s"},
                {"gameMode.changed", "Your game mode has been updated to %s"},
                {"gameMode.adventure", "Adventure Mode"},
                {"gameMode.creative", "Creative Mode"},
                {"gameMode.hardcore", "Hardcore Mode!"},
                {"gameMode.spectator", "Spectator Mode"},
                {"gameMode.survival", "Survival Mode"},
                {"multiplayer.player.joined", "%s joined the game"},
                {"multiplayer.player.joined.renamed", "%s (formerly known as %s) joined the game"},
                {"multiplayer.player.left", "%s left the game"},
                {"commands.message.display.outgoing", "You whisper to %s: %s"},
                {"commands.message.display.incoming", "%s whispers to you: %s"},
                {"disconnect.genericReason", "%s"},
                {"disconnect.timeout", "Timed out"},
                {"disconnect.closed", "Connection closed"},
                {"disconnect.loginFailedInfo", "Failed to login: %s"},
                {"death.attack.generic", "%1$s died"},
                {"death.attack.player", "%1$s was slain by %2$s"},
                {"death.attack.mob", "%1$s was slain by %2$s"},
                {"death.attack.player.item", "%1$s was slain by %2$s using %3$s"},
                {"death.attack.arrow", "%1$s was shot by %2$s"},
                {"death.attack.fall", "%1$s hit the ground too hard"},
                {"death.attack.outOfWorld", "%1$s fell out of the world"},
                {"death.attack.lava", "%1$s tried to swim in lava"},
                {"death.attack.drown", "%1$s drowned"},
                {"death.attack.inWall", "%1$s suffocated in a wall"},
            };
            auto entry = std::ranges::find(messages, key, &Template::key);
            const auto* fallback = v.Find("fallback");
            if (entry != std::end(messages) || (fallback && fallback->IsString())) {
                const std::string_view pattern =
                    entry != std::end(messages) ? entry->pattern : fallback->StringOrEmpty();
                size_t start = 0, nextArg = 0;
                for (size_t i = 0; i < pattern.size();) {
                    if (pattern[i] != '%') {
                        ++i;
                        continue;
                    }
                    literal(pattern.substr(start, i - start), style);
                    size_t j = i + 1, index = 0;
                    if (j < pattern.size() && pattern[j] == '%') {
                        literal("%", style);
                        i = j + 1;
                        start = i;
                        continue;
                    }
                    while (j < pattern.size() && pattern[j] >= '0' && pattern[j] <= '9') {
                        index = index * 10 + size_t(pattern[j] - '0');
                        ++j;
                    }
                    if (j < pattern.size() && pattern[j] == '$' && index && j + 1 < pattern.size() &&
                        pattern[j + 1] == 's') {
                        arg(index - 1);
                        i = j + 2;
                    } else if (j == i + 1 && j < pattern.size() && pattern[j] == 's') {
                        arg(nextArg++);
                        i = j + 1;
                    } else {
                        literal("%", style);
                        ++i;
                    }
                    start = i;
                }
                literal(pattern.substr(start), style);
            } else {
                literal(key, style);
                if (args && args->IsArray())
                    for (size_t i = 0; i < args->ArrayOrEmpty().size(); i++) {
                        literal(" ", style);
                        arg(i);
                    }
            }
        }
        if (auto* extra = v.Find("extra"); extra && extra->IsArray())
            for (const auto& x : extra->ArrayOrEmpty())
                AppendChat(x, style, written, out, depth + 1, actions, action);
    }

    // Java limits are measured in UTF-16 units. Strip disallowed characters before truncating.
    std::optional<std::string> OutgoingChat(std::string_view message, size_t limit) {
        std::string text;
        text.reserve(message.size());
        for (size_t i = 0; i < message.size(); ++i) {
            const unsigned char c = static_cast<unsigned char>(message[i]);
            if (c < 0x20 || c == 0x7f)
                continue;
            if (c == 0xc2 && i + 1 < message.size() && static_cast<unsigned char>(message[i + 1]) == 0xa7) {
                ++i;
                continue;
            }
            text.push_back(static_cast<char>(c));
        }
        const auto first = text.find_first_not_of(' ');
        if (first == std::string::npos)
            return std::nullopt;
        text = text.substr(first, text.find_last_not_of(' ') - first + 1);
        size_t units = 0, end = 0;
        while (end < text.size()) {
            const unsigned char c = static_cast<unsigned char>(text[end]);
            const size_t len = c < 0x80 ? 1 : c < 0xe0 ? 2 : c < 0xf0 ? 3 : 4, width = len == 4 ? 2 : 1;
            if (units + width > limit || end + len > text.size())
                break;
            units += width;
            end += len;
        }
        text.resize(end);
        if (text.empty())
            return std::nullopt;
        return text;
    }
}
